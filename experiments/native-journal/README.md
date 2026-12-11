# Native journal benchmark (experimental)

This is a native C++17 comparison harness, not the Diagnostics Runtime and not a final journal implementation. It intentionally does not settle the Runtime's primary implementation language.

## Backends

- Binary append-only: fixed 52-byte big-endian frame, version marker, sequence and CRC32.
- JSONL: one allowlisted synthetic integer event per line.
- SQLite: WAL mode, `synchronous=FULL`, one transaction per batch.

All backends use the same logical event fields and batch size. Binary and JSONL flush their C++ stream and then request `fdatasync` on POSIX or `FlushFileBuffers` on Windows once per batch. SQLite commits one FULL-synchronous transaction per batch. Actual durability remains bounded by filesystem, drivers, device caches and hardware.

## Metrics

The JSON artifact separates:
- append/insert call latency p50/p95/p99 (does not include the later batch sync/commit);
- batch durability latency p50/p95/p99;
- throughput, bytes/event, recovered count and recovery status.

These are distributions measured around individual append/insert calls and batch sync/commit calls, respectively. They are not end-to-end application API latency measurements.

## Build locally

Requires CMake 3.16+, a C++17 compiler and SQLite development headers/library.

```sh
cmake -S experiments/native-journal -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/native_journal_benchmark --events 20000 --batch 100 --output native-results.json
```

Windows CI uses the runner's vcpkg SQLite package; Ubuntu CI uses the distribution SQLite development package. Record compiler and dependency versions with any formal report.

## Limitations

- Initial matrix is Linux x64 and Windows x64; x86 and Windows 7 are not covered yet.
- No power-loss/hardware-failure simulation, multi-process contention, disk-full injection, or broad corruption campaign yet. A four-thread/four-connection SQLite WAL writer test (1,000 total rows, batched commits) passed on Ubuntu x64 and Windows x64 in CI run 48799520182. A follow-up test now runs a read-only connection concurrently with those writers and checks that observed row counts never decrease; CI validation of this reader/writer addition is pending. These tests do not validate binary/JSONL concurrent append behavior or multi-process contention.
- CRC32 detects accidental corruption; it is not authentication or tamper protection.
- Built-in fault checks append a truncated binary tail, flip a byte to trigger CRC failure, and append an incomplete JSONL tail. CI run 48798748716 passed these checks on Ubuntu x64 and Windows x64, retaining the complete preceding records.
- CPU/RAM and executable/dependency footprint are not measured yet. SQLite self-tests now check PRAGMA integrity_check, detection after truncating a database copy, and rollback of an uncommitted transaction when the connection closes; all checks passed on Ubuntu x64 and Windows x64 in CI run 48798748716; the concurrent-writer test also passed on both in run 48799520182. These are controlled logical tests, not power-loss or abrupt-process-crash tests.
- The benchmark is exploratory. Do not select the Runtime backend or claim production durability from these results.
