# Native journal benchmark (experimental)

Native C++17 experiment only. It does not choose the Runtime's predominant language, define the production journal format, or implement Runtime.

## Compared backends

- Binary append-only: fixed 48-byte allowlisted event record plus CRC32.
- JSONL: same logical fields, one JSON object per line.
- SQLite: prepared statement, WAL mode, `synchronous=FULL`, transaction per batch.

Reports per-event operation latency p50/p95/p99, total throughput, main-file size, recovered record count, and success of OS durability synchronization. Binary and JSONL flush and call fsync/FlushFileBuffers at each batch boundary; SQLite commits each batch with WAL + synchronous=FULL. Per-event latency excludes batch commit/sync cost; throughput includes all batch syncs and final sync. Interpret separately.

## Build

Requires CMake 3.20+, C++17, and network access during configure to fetch the pinned SQLite 3.46.1 amalgamation from sqlite.org.

```sh
cmake -S experiments/native-journal -B build
cmake --build build --config Release
./build/journal_benchmark --events 10000 --batch 100
```

## Limitations

- First target: Linux and Windows x64; not yet x86 or Windows 7.
- Binary layout uses native struct representation; endianness/padding are not a production contract.
- CRC32 detects accidental corruption, not tampering/authenticity.
- Binary/JSONL call fsync (POSIX) or FlushFileBuffers (Windows) after close. SQLite uses WAL + FULL and checkpoints before final file sync. Actual guarantees remain filesystem/device-dependent.
- SQLite sidecars may exist during operation; reported size is the main DB after checkpoint.
- Basic read-back only; no crash-injection, torn-write matrix, disk-full, concurrent writers, CPU/RAM, executable footprint or hardware qualification yet.
- p50/p95/p99 describe the per-event write/insert operation, not end-to-end durable batch latency.
- Do not treat results as directly equivalent to the previous Python prototype.
