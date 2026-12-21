# Multiprocess file-writer locking experiment

**Status:** initial implementation and four-process CI test passed on Ubuntu x64 and Windows x64 (run 48815952673). Forced-termination, lock-timeout and concurrent-write recovery edge cases remain open.  
**Scope:** local files on one host; four independent writer processes; Windows x64 and Linux x64.  
**Not a production Runtime decision.**

## 1. Why this experiment is needed

The SQLite WAL experiment now passes with four independent processes. The binary append-only and JSONL prototypes still open a single output stream and have no interprocess coordination. Concurrent append alone is not a sufficient contract: writes may be split, interleaved, reordered, or synchronized inconsistently, and recovery currently assumes a single contiguous sequence.

Do not share a binary or JSONL journal between processes until a coordination protocol is specified and tested.

## 2. Candidate protocol

For the next POC, use a dedicated sidecar lock file per journal:

- Binary journal: `events.bin.lock`
- JSONL journal: `events.jsonl.lock`

The lock file is coordination metadata, not journal content. Its existence does not mean the lock is held. The operating system's lock state is authoritative.

Platform primitives:

| Platform | Exclusive lock | Unlock / release |
|---|---|---|
| Windows | `LockFileEx` on a dedicated byte range in a lock-file handle | `UnlockFileEx`, then close handle |
| Linux/POSIX | `flock(LOCK_EX)` on a lock-file descriptor | `flock(LOCK_UN)`, then close descriptor |

The lock must be acquired before opening/appending to the journal and held through the batch write and durable sync. It must be released on every success and error path by RAII/scope cleanup. The lock file must remain stable; do not delete/recreate it while processes may be using it, because that can create separate lock domains for different inodes/handles.

## 3. Batch protocol

1. Open the stable sidecar lock file.
2. Acquire exclusive lock with a bounded wait/timeout.
3. Open journal in append mode only after acquiring the lock.
4. Append a complete batch of records.
5. Flush userspace buffers and request OS-level durable synchronization (`FlushFileBuffers` on Windows; `fdatasync` on Linux).
6. Close the journal handle.
7. Release the sidecar lock.

The lock spans synchronization, not just the write call. This prevents another cooperating writer from appending while the prior writer's batch is still being committed.

Each record carries a globally unique/assigned sequence for the test. The POC may use disjoint deterministic ranges per writer, but recovery must validate uniqueness and completeness without assuming that records from different writers appear in numeric order. Physical append order is lock-acquisition order, not necessarily sequence order.

## 4. Test plan

- Four independent child processes per backend (binary and JSONL).
- 250 records per process; 1,000 total records.
- Batches of 25 records.
- Each process opens its own lock-file handle and journal handle.
- Verify exactly 1,000 complete records, 1,000 unique sequence IDs, no malformed/interleaved record, and all expected IDs present.
- Verify lock release after a child exits normally.
- Add a controlled child termination while holding the lock; verify the OS releases the lock when the process exits and another writer can continue. This is process-exit behavior, not power-loss simulation.
- Test bounded lock timeout and error reporting.
- Run on Ubuntu x64/GCC and Windows x64/MSVC.
- Keep SQLite multi-process test as a separate control; do not compare its transactional semantics directly with file locking.

## 5. Important caveats

- This is a single-host local-filesystem protocol. Network shares, SMB/NFS, removable media and synchronization folders require separate testing and may have different lock/durability semantics.
- All writers must cooperate and use the same canonical lock-file path. A non-cooperating process can still corrupt the journal.
- The lock file's directory and ACL/permissions must prevent untrusted replacement or deletion.
- Lock acquisition timeout, process termination, filesystem errors, partial writes, short writes, and sync failures must be explicit test cases.
- An OS lock does not make a multi-record batch atomic after power loss. Recovery still needs framed records, checksums, sequence validation and incomplete-tail handling.
- File locking serializes writers and can increase latency. The POC must measure contention wait time separately from append and durable-sync latency.
- No cross-machine guarantee is implied.

## 6. Alternatives and trade-offs

| Option | Advantages | Costs / risks | Current status |
|---|---|---|---|
| OS sidecar lock (LockFileEx / flock) | Small dependency footprint; explicit serialization; fits current file formats | Platform-specific code; lock-file lifecycle/ACL concerns; all writers must cooperate; serialization limits throughput | Candidate for POC |
| Single-writer Supervisor/service | One owner serializes writes; simpler journal format and ordering | IPC, process lifecycle, queueing, Supervisor availability and recovery become critical | Architectural alternative; not tested here |
| SQLite WAL | Mature transactions, recovery and multiprocess coordination | Larger dependency/runtime footprint; SQLite-specific operational behavior; still needs deployment and fault testing | Multiprocess POC passed on Ubuntu/Windows |
| Unlocked append | Very little code | No defensible guarantee against interleaving, ordering ambiguity or partial records across processes | Rejected |

## 7. Acceptance gate

Do not call binary/JSONL multiprocess writing validated until both CI platforms pass the complete test matrix and the uploaded artifacts show the expected counts, uniqueness, recovery, lock-release-after-process-exit and no malformed records. Do not select a final Runtime backend based only on this POC.
