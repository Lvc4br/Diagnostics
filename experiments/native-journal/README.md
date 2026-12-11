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
- No power-loss/hardware-failure simulation, multi-process contention, disk-full injection, or broad corruption campaign yet. A four-thread/four-connection SQLite WAL writer test (1,000 total rows, batched commits) and a read-only connection running concurrently with those writers both passed on Ubuntu x64 and Windows x64 in CI run 48800305774. The reader test checks monotonic row counts and requires an intermediate committed snapshot. These tests cover threads/connections in one process only; they do not validate binary/JSONL concurrent append behavior or multi-process contention.
- CRC32 detects accidental corruption; it is not authentication or tamper protection.
- Built-in fault checks append a truncated binary tail, flip a byte to trigger CRC failure, and append an incomplete JSONL tail. CI run 48798748716 passed these checks on Ubuntu x64 and Windows x64, retaining the complete preceding records.
- CPU/RAM and executable/dependency footprint are not measured yet. SQLite self-tests now check PRAGMA integrity_check, detection after truncating a database copy, and rollback of an uncommitted transaction when the connection closes; all checks passed on Ubuntu x64 and Windows x64 in CI run 48798748716; the concurrent-writer test passed on both in run 48799520182, and the concurrent reader/writer test passed on both in run 48800305774. These are controlled logical tests, not power-loss or abrupt-process-crash tests.
- The benchmark is exploratory. Do not select the Runtime backend or claim production durability from these results.


## SQLite multi-process validation

CI run 48810272826 passed on Ubuntu x64 (GCC) and Windows x64 (MSVC). Four independent child processes, each with its own SQLite connection, wrote 250 rows each (1,000 total) using WAL, `synchronous=FULL`, a 15-second busy timeout, and 25-row transactions. The test verified 1,000 rows, 1,000 unique sequence values, and `PRAGMA integrity_check = ok`.

The first Windows attempt failed while launching child processes through `std::system` because of Windows command-line quoting/path handling. The launcher was changed to `CreateProcessW` on Windows; Linux retains its platform-specific launcher. The corrected run passed on both CI platforms.

This is evidence for SQLite multi-process writers on one CI host, not cross-machine/network-share coordination or proof against power loss, hardware failure, disk-full conditions, or all crash points. Binary and JSONL do not yet have a tested multi-process locking protocol. Do not enable multiple writers for those files until an explicit cross-platform coordination design is implemented and tested. This experiment still does not select the Runtime backend.


## Next experiment: binary/JSONL multi-process coordination

A design proposal is recorded in [MULTIPROCESS_FILE_LOCKING_POC.md](../../docs/MULTIPROCESS_FILE_LOCKING_POC.md). It proposes a stable sidecar lock file with `LockFileEx` on Windows and `flock` on Linux, holding the exclusive lock across each batch write and durable sync. It also defines process-exit, timeout, recovery, ordering, and acceptance tests.

This is only a design proposal: no binary/JSONL locking implementation has been validated yet. The lock serializes cooperating writers on one host; it does not establish network-share or cross-machine guarantees. A single-writer Supervisor remains an architectural alternative with different IPC and lifecycle costs.


## Binary/JSONL multi-process locking — initial CI pass

CI run 48815952673 passed on Ubuntu x64/GCC and Windows x64/MSVC. Four independent child processes per format wrote 250 records each (1,000 total), in batches of 25. The prototype uses a stable sidecar lock file and holds the exclusive OS lock through batch append and durable sync: `flock` on Linux and `LockFileEx` on Windows.

Both uploaded artifacts report successful binary and JSONL multi-process writing and complete recovery. This is a same-host CI result only; it does not cover network shares, cross-machine coordination, power loss, or every crash point.

**Open test gaps:** forced process termination while holding the lock, a dedicated lock-timeout test, binary truncated-tail recovery after concurrent writes, and rejection of a JSONL final record without a newline. The JSONL validator needs an explicit final-newline check before this recovery behavior can be considered validated. No production backend is selected.


## Forced termination while holding the lock — passed

CI run 48819395760 passed on Ubuntu x64/GCC and Windows x64/MSVC. For both binary and JSONL journals, a child process acquires the sidecar lock and signals readiness; the parent forcibly terminates it (`SIGKILL` on Linux, `TerminateProcess` on Windows), then starts another writer and verifies that the lock can be acquired and the new record recovered.

Both artifacts report `binary_forced_termination_releases_lock=true` and `jsonl_forced_termination_releases_lock=true`. They also retain passing multi-process writes, JSONL incomplete-tail detection, SQLite concurrency/integrity checks, and recovery of all 20,000 benchmark events.

This demonstrates OS lock release after owner-process termination in these same-host CI tests. It does **not** prove atomic rollback of a partially written batch, power-loss durability, hardware-failure behavior, or network-share semantics. Next: add a bounded lock-acquisition timeout test with a watchdog and guaranteed cleanup, then controlled write/sync failure tests. No backend is selected.


## Bounded lock acquisition timeout — passed

CI run 48821147812 passed on Ubuntu x64/GCC and Windows x64/MSVC. With a child process holding the exclusive sidecar lock, the test repeatedly attempts nonblocking acquisition until the configured 250 ms deadline. It requires acquisition to remain blocked and measured elapsed time to stay between 200 ms and 1,500 ms, then forcibly terminates the lock owner and verifies release.

Both artifacts report `binary_lock_timeout_bounded=true` and `jsonl_lock_timeout_bounded=true`, alongside the forced-termination lock-release checks and prior multiprocess/recovery checks.

This validates bounded waiting in the experiment, not a production Runtime timeout policy. Production semantics still need explicit retry, cancellation, queue, and host-nonblocking rules. Same-host local-filesystem limitation remains; no power-loss, partial-batch atomicity, or network-share claim is made.

Next: inject controlled write and sync failures through a test I/O abstraction, distinguishing accepted, written, synchronized, and recoverable records. No backend is selected.


## Controlled journal I/O failures — passed

CI run 48821951146 passed on Ubuntu x64/GCC 15.2 and Windows x64/MSVC 1952. Both artifacts report:
- `write_failure_detected=true`
- `partial_record_recovered=true`
- `sync_failure_not_confirmed=true`

The tests cover three deliberately controlled cases: a write/open failure using a nonexistent parent directory; a binary journal containing one complete frame followed by a 17-byte partial frame, where the complete prior frame is recovered and the damaged tail detected; and an injected sync failure after the userspace stream is flushed, where the test refuses to report durable success.

**Important limits:** the write failure is not disk-full; the partial frame is a deterministic short-write simulation, not a real power interruption; and sync failure is injected by a test hook, not returned by a real OS `FlushFileBuffers`/`fdatasync` failure. Immediate readback after injected sync failure does not prove survival after power loss. The new failure tests do not yet cover equivalent JSONL short-write positions or all points within a batch.

The result reinforces a mandatory state distinction: API-accepted, written, OS-sync-requested/succeeded, recoverable after reopen, and independently persisted by Supervisor are separate facts. A failed sync must never be reported as durable confirmation. No backend is selected.


## JSONL controlled I/O failures — passed

GitHub Actions run 48823652030 passed on Ubuntu x64/GCC 15.2 and Windows x64/MSVC 1952. The corrected commit is `a092fcd8f1e8cc7205991959df45b47ea17fc9ed`; artifacts `16543679356` (Ubuntu) and `16544480107` (Windows) were downloaded and inspected.

Both artifacts report:
- `jsonl_partial_record_recovered=true`
- `jsonl_sync_failure_not_confirmed=true`
- `write_failure_detected=true`
- `partial_record_recovered=true`
- `sync_failure_not_confirmed=true`

The JSONL partial-tail test writes one complete line followed by only 19 bytes of the next line, without a terminating newline. Recovery must retain the complete prior line and flag the incomplete tail. The JSONL sync-failure test writes a complete line, flushes the userspace stream, injects a deterministic sync failure, and requires that durable success is not reported.

The first revision omitted the two new JSONL fields from the result JSON even though the workflow asserted them, so artifact validation failed with missing keys on both platforms. Commit `a092fcd` added the missing serialization. The subsequent CI run passed on both platforms and both artifacts contain the expected true values.

The artifacts also retain passing multiprocess binary/JSONL writes, recovery, forced-termination lock release, bounded lock timeout, SQLite integrity/concurrency checks, and recovery of all 20,000 benchmark events.

**Limits:** the partial line and sync failure are controlled test injections, not real power loss or OS-reported hardware sync failure. The write failure is not disk-full. Same-host CI only; no network-share, cross-machine, Win7, x86, or old EGT hardware guarantee. No backend is selected.