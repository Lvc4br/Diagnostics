#!/usr/bin/env python3
"""Experimental, format-level journal comparison; not a Runtime benchmark.

Compares append-only binary frames, JSONL and SQLite using the same synthetic
allowlisted event fields. Results characterize this Python prototype only.
"""
from __future__ import annotations

import argparse
import json
import os
import sqlite3
import statistics
import struct
import tempfile
import time
import zlib
from pathlib import Path

MAGIC = b"DGE1"
VERSION = 1
FRAME = struct.Struct(">4sHHQQIIIiQI")
BATCH_DEFAULT = 100


def event(seq: int) -> dict[str, int]:
    return {
        "sequence": seq,
        "timestamp_ns": 1_800_000_000_000_000_000 + seq,
        "event_code": 1001 + (seq % 17),
        "severity": 1 + (seq % 4),
        "operation_code": 200 + (seq % 11),
        "result_code": 0 if seq % 13 else -7,
        "duration_ms": seq % 5000,
    }


def encode_frame(item: dict[str, int]) -> bytes:
    values = (
        MAGIC, VERSION, FRAME.size, item["sequence"], item["timestamp_ns"],
        item["event_code"], item["severity"], item["operation_code"],
        item["result_code"], item["duration_ms"], 0,
    )
    raw = FRAME.pack(*values)
    checksum = zlib.crc32(raw[:-4]) & 0xFFFFFFFF
    return raw[:-4] + struct.pack(">I", checksum)


def recover_binary(path: Path) -> tuple[int, bool]:
    valid = 0
    damaged_tail = False
    with path.open("rb") as stream:
        while True:
            raw = stream.read(FRAME.size)
            if not raw:
                break
            if len(raw) != FRAME.size:
                damaged_tail = True
                break
            values = FRAME.unpack(raw)
            if values[0] != MAGIC or values[1] != VERSION or values[2] != FRAME.size:
                damaged_tail = True
                break
            if zlib.crc32(raw[:-4]) & 0xFFFFFFFF != values[-1]:
                damaged_tail = True
                break
            if values[3] != valid + 1:
                damaged_tail = True
                break
            valid += 1
    return valid, damaged_tail


def recover_jsonl(path: Path) -> tuple[int, bool]:
    valid = 0
    damaged_tail = False
    with path.open("rb") as stream:
        for line in stream:
            try:
                item = json.loads(line)
                if item["sequence"] != valid + 1:
                    raise ValueError("sequence")
                valid += 1
            except (ValueError, KeyError, json.JSONDecodeError):
                damaged_tail = True
                break
    return valid, damaged_tail


def run_binary(root: Path, count: int, batch: int) -> dict:
    path = root / "events.bin"
    latencies = []
    started = time.perf_counter()
    with path.open("wb", buffering=0) as stream:
        for first in range(1, count + 1, batch):
            batch_start = time.perf_counter()
            end = min(first + batch, count + 1)
            for seq in range(first, end):
                stream.write(encode_frame(event(seq)))
            stream.flush()
            os.fsync(stream.fileno())
            elapsed = (time.perf_counter() - batch_start) / (end - first)
            latencies.extend([elapsed] * (end - first))
    write_seconds = time.perf_counter() - started
    recovered, damaged = recover_binary(path)
    return result("binary_append_only", path.stat().st_size, write_seconds,
                  latencies, recovered, damaged)


def run_jsonl(root: Path, count: int, batch: int) -> dict:
    path = root / "events.jsonl"
    latencies = []
    started = time.perf_counter()
    with path.open("wb", buffering=0) as stream:
        for first in range(1, count + 1, batch):
            batch_start = time.perf_counter()
            end = min(first + batch, count + 1)
            for seq in range(first, end):
                stream.write(json.dumps(event(seq), separators=(",", ":")).encode() + b"\n")
            stream.flush()
            os.fsync(stream.fileno())
            elapsed = (time.perf_counter() - batch_start) / (end - first)
            latencies.extend([elapsed] * (end - first))
    write_seconds = time.perf_counter() - started
    recovered, damaged = recover_jsonl(path)
    return result("jsonl", path.stat().st_size, write_seconds,
                  latencies, recovered, damaged)


def run_sqlite(root: Path, count: int, batch: int) -> dict:
    path = root / "events.sqlite3"
    connection = sqlite3.connect(path)
    connection.execute("PRAGMA journal_mode=WAL")
    connection.execute("PRAGMA synchronous=FULL")
    connection.execute("""
        CREATE TABLE events (
            sequence INTEGER PRIMARY KEY,
            timestamp_ns INTEGER NOT NULL,
            event_code INTEGER NOT NULL,
            severity INTEGER NOT NULL,
            operation_code INTEGER NOT NULL,
            result_code INTEGER NOT NULL,
            duration_ms INTEGER NOT NULL
        )
    """)
    latencies = []
    started = time.perf_counter()
    for first in range(1, count + 1, batch):
        batch_start = time.perf_counter()
        end = min(first + batch, count + 1)
        with connection:
            connection.executemany(
                "INSERT INTO events VALUES (?, ?, ?, ?, ?, ?, ?)",
                [(e["sequence"], e["timestamp_ns"], e["event_code"],
                  e["severity"], e["operation_code"], e["result_code"],
                  e["duration_ms"]) for e in (event(seq) for seq in range(first, end))]
            )
        elapsed = (time.perf_counter() - batch_start) / (end - first)
        latencies.extend([elapsed] * (end - first))
    write_seconds = time.perf_counter() - started
    recovered = connection.execute("SELECT COUNT(*) FROM events").fetchone()[0]
    connection.execute("PRAGMA wal_checkpoint(TRUNCATE)")
    connection.close()
    total_size = sum(p.stat().st_size for p in root.glob("events.sqlite3*"))
    return result("sqlite_wal_full", total_size, write_seconds,
                  latencies, recovered, False)


def result(name: str, size: int, seconds: float, latencies: list[float],
           recovered: int, damaged: bool) -> dict:
    ordered = sorted(latencies)
    p95 = ordered[min(len(ordered) - 1, int(len(ordered) * 0.95))]
    p99 = ordered[min(len(ordered) - 1, int(len(ordered) * 0.99))]
    return {
        "backend": name,
        "events_written": len(latencies),
        "events_recovered": recovered,
        "bytes_total": size,
        "bytes_per_event": round(size / len(latencies), 2),
        "write_seconds": round(seconds, 6),
        "events_per_second": round(len(latencies) / seconds, 2),
        "batch_amortized_latency_us_p95": round(p95 * 1_000_000, 2),
        "batch_amortized_latency_us_p99": round(p99 * 1_000_000, 2),
        "recovery_complete": recovered == len(latencies) and not damaged,
    }


def corruption_check(root: Path, count: int) -> dict:
    path = root / "corruption.bin"
    with path.open("wb") as stream:
        for seq in range(1, count + 1):
            stream.write(encode_frame(event(seq)))
    with path.open("r+b") as stream:
        stream.truncate(max(0, path.stat().st_size - FRAME.size // 2))
    recovered, damaged = recover_binary(path)
    return {
        "test": "binary_truncated_final_frame",
        "expected_valid_events": max(0, count - 1),
        "recovered_events": recovered,
        "damaged_tail_detected": damaged,
        "passed": recovered == max(0, count - 1) and damaged,
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--events", type=int, default=20000)
    parser.add_argument("--batch", type=int, default=BATCH_DEFAULT)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.events < 1 or args.batch < 1:
        parser.error("--events and --batch must be positive")
    with tempfile.TemporaryDirectory(prefix="diag-journal-") as temp:
        root = Path(temp)
        results = [
            run_binary(root, args.events, args.batch),
            run_jsonl(root, args.events, args.batch),
            run_sqlite(root, args.events, args.batch),
            corruption_check(root, min(args.events, 1000)),
        ]
    payload = {
        "classification": "experimental_python_format_comparison_not_runtime_performance",
        "events": args.events,
        "batch_size": args.batch,
        "results": results[:3],
        "integrity_test": results[3],
        "notes": [
            "All backends use synthetic allowlisted integer fields only.",
            "Binary and JSONL fsync once per batch; SQLite uses WAL and synchronous=FULL with one transaction per batch.",
            "Latency values are batch-amortized estimates, not per-event latency distributions.",
            "SQLite size includes remaining database sidecars after checkpoint and close.",
            "This Python prototype does not predict native C/C++ Runtime performance.",
            "Filesystem, OS, runner, cache and hardware materially affect results."
        ],
    }
    rendered = json.dumps(payload, indent=2)
    if args.output:
        args.output.write_text(rendered + "\n", encoding="utf-8")
    print(rendered)
    return 0 if results[3]["passed"] and all(r["recovery_complete"] for r in results[:3]) else 1


if __name__ == "__main__":
    raise SystemExit(main())
