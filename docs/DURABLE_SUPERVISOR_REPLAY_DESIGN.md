# Durable Runtime → Supervisor replay — design proposal

**Status:** protocol v2 implementation and restart/replay E2E passed Windows x64 CI run [48855540832](https://github.com/Lvc4br/Diagnostics/actions/runs/48855540832). This design remains the acceptance baseline; production security and broader fault gates remain open.

## 1. Objective

Preserve every locally persisted event until the Supervisor has independently persisted it. If either process exits, the connection breaks, or an ACK is lost, the Runtime must resume forwarding after restart/reconnection without losing events or creating duplicate Supervisor journal records.

The Runtime journal remains authoritative. Supervisor availability must never block the host application's event-submission thread or cause the host application to fail.

## 2. Identity and ordering

- Each Runtime storage installation has a random 128-bit `runtime_instance_id`, generated once and stored in its protected data directory. It is not derived from hardware, user, host name, network, or project content.
- Every local event has a monotonically increasing 64-bit sequence within that installation. The sequence already exists in the Runtime journal and is preserved across process restarts.
- Each event has a stable event identity derived from (runtime_instance_id, sequence), or an independently generated ID persisted inside the journal record. It must not be regenerated on resend.
- Each IPC connection gets a fresh random session ID. Session identity is not event identity and does not reset the durable event sequence.
- One Supervisor remains associated with one host application instance and its data directory for the MVP. A different Runtime installation identity is a separate journal namespace.

## 3. Durable acknowledgement contract

The Supervisor journal is the authoritative durable high-water mark for the Runtime installation. Runtime does not need to persist a separate ACK watermark in the current MVP; each new IPC session asks the Supervisor for its journal-derived high-water mark.

1. Runtime writes an event to its local journal and flushes it.
2. Runtime sends the oldest event with sequence greater than the durable ACK watermark.
3. Supervisor validates identity, session, sequence, event schema and integrity.
4. If the sequence is exactly the next expected sequence, Supervisor appends the event to its independent journal and flushes it before ACK.
5. If the sequence is equal to or below the Supervisor's already persisted high-water mark, Supervisor treats it as a replay only if it can establish that this sequence was previously accepted for this Runtime identity. It does not append a second copy. A conflicting identity/payload must be rejected where evidence is available.
6. If the sequence skips ahead, Supervisor rejects it and reports the expected sequence; it must not silently advance the watermark.
7. Runtime validates the ACK and atomically persists its new contiguous watermark before considering that event independently acknowledged.
8. If the process crashes after Supervisor persistence but before Runtime watermark persistence, Runtime resends the same event; Supervisor deduplicates it and re-ACKs.
9. If Supervisor is unavailable, Runtime retains the local event and retries with bounded backoff. It continues to accept and locally persist new events subject to the existing bounded in-memory queue and storage policy.

An ACK is not evidence of Manager receipt, central backup, or physical power-loss survival beyond the documented local durability primitives.

## 4. Recovery and replay

- On Runtime initialization, validate the full local journal before replay. Never skip a corrupt record or invent a missing event.
- Validate the stable installation identity file. If absent, create it atomically; if malformed or truncated, fail closed and preserve it. The Supervisor's journal is authoritative for acknowledged progress; if Supervisor is unavailable, retain the local journal and wait for a future handshake.
- Replay records strictly in sequence order, streaming one record at a time. Do not load the full journal into memory and do not impose a total-history cap.
- Process replay before newer live events to preserve sequence continuity.
- A connection failure leaves the ACK watermark unchanged. Reconnect with a fresh session and retry the same event identity and sequence.
- Runtime's public event call remains bounded and nonblocking with respect to IPC. IPC and replay run only on the worker.
- A configured retry schedule must be bounded and interruptible (initial delay, capped exponential backoff, jitter only if deterministic tests can inject the source). Shutdown remains bounded and does not delete unacknowledged records.

## 5. Supervisor recovery and deduplication

- On startup, Supervisor validates its append-only journal, including frame size, version, CRC and sequence continuity for each Runtime identity it accepts.
- Supervisor reconstructs the durable high-water mark from the journal itself; an in-memory counter is never authoritative.
- MVP assumes one Runtime identity per Supervisor data directory. If a second identity appears, reject it unless explicit multi-instance storage/indexing is implemented.
- For the one-identity MVP, the journal's last committed record provides the high-water mark. The crash window after append+flush but before ACK is resolved by recognizing the same sequence and re-ACKing without appending again.
- A replay older than the last record is only safe to ACK if a durable deduplication index or exact prior-record lookup establishes that it was already accepted. Otherwise reject and require reconciliation; never guess.
- A sequence gap, malformed record, CRC mismatch or truncated tail moves Supervisor to a degraded/fail-closed state. Preserve the original journal and do not append beyond an unresolved damaged tail.

## 6. Persistence format and migration

- Any change to Runtime journal records or Supervisor frames requires an explicit format version bump and backward-compatibility policy.
- Runtime installation identity and ACK watermark use versioned, checksummed records.
- ACK watermark updates must be atomic: write a temporary file, flush it, replace the previous state using a platform-appropriate atomic operation, and flush the containing directory where supported. A partial update must never be interpreted as a valid higher watermark.
- Supervisor's persistent identity/high-water state is reconstructed from its journal; do not trust a standalone mutable counter without cross-checking the journal.
- Existing v1 experimental journals must remain readable. If migration cannot be proven lossless, preserve the original and require a new versioned journal rather than silently rewriting it.

## 7. Security boundary

This increment improves delivery semantics, not full IPC authentication. CRC32 detects accidental corruption only. Before production:
- authenticate the peer process and establish a fresh per-session secret;
- use a reviewed MAC/AEAD construction with replay protection and key lifecycle;
- bind every frame to runtime identity, session, sequence, event identity and protocol version;
- restrict pipe ACLs and data-directory ACLs;
- reject oversized, malformed, out-of-order and unexpected messages;
- do not accept a client identity based only on a caller-supplied identifier.

## 8. Required fault-injection tests

1. Supervisor absent at Runtime startup; later launch Supervisor and verify backlog replay.
2. Supervisor exits before receiving an event; Runtime restarts; verify all events replay.
3. Supervisor flushes an event then exits before ACK; verify resend is deduplicated and journal contains one copy.
4. Runtime receives ACK then exits before persisting watermark; verify duplicate ACK path.
5. Runtime persists watermark then restarts; verify acknowledged prefix is not resent.
6. Several unacknowledged events followed by restart; verify exact ordered replay and no memory growth proportional to journal size.
7. Supervisor restarts with existing journal; verify high-water reconstruction.
8. Sequence gap, duplicate, older replay, conflicting duplicate payload, corrupt frame and truncated tail.
9. Disk full, write failure, flush failure, ACK loss and IPC timeout.
10. Shutdown during replay and during reconnect; verify bounded return and no deletion.
11. Runtime journal corruption; verify fail-closed behavior and preservation of original bytes.
12. Windows x64 CI first; Linux Runtime-only regression CI; Windows 7, x86 and EGT hardware remain separate gates.

## 9. Acceptance criteria

- No locally persisted event is deleted by the replay mechanism.
- Supervisor journal contains at most one accepted record per Runtime identity and sequence.
- ACK is emitted only after independent persistence or proven prior persistence.
- Runtime never skips beyond the Supervisor-reported high-water mark; Supervisor never advances its high-water mark over a gap.
- Restart at every persistence/ACK boundary yields either replay or a verified duplicate ACK, never silent loss.
- Host event submission remains independent of Supervisor availability.
- Memory use during replay is bounded independently of total journal length.
- All fault-injection tests above pass before marking the feature validated.

## 10. Implementation sequence

A. Add stable Runtime identity and versioned durable ACK state, with tests for atomic write/recovery.
B. Extend the wire protocol to carry persistent sequence/event identity and an explicit duplicate/expected-sequence response.
C. Add Supervisor startup journal scan, high-water reconstruction and safe deduplication.
D. Refactor Runtime worker to stream replay before live events, with bounded retry/backoff.
E. Add fault-injection E2E tests and measure CPU, memory, disk I/O and latency.


## Implementation progress

- Stage A: random stable Runtime installation ID is stored in `runtime-instance.bin`; existing file size/content is validated and invalid identity state fails closed.
- Stage B: wire protocol bumped to v2; event sequence is the Runtime journal sequence, event identity is stable from installation identity + sequence, and HELLO_ACK reports Supervisor's durable high-water mark.
- Stage C: Supervisor scans its journal at startup, validates contiguous sequence and identity, reconstructs high-water state, rejects gaps, and re-ACKs a matching duplicate of the last committed event without appending it again.
- Stage D: Runtime worker streams local journal records one at a time after the remote high-water mark and retries with a one-second bounded polling interval. Live events are still persisted locally before forwarding.
- Stage E: end-to-end smoke test now exercises Runtime restart, Supervisor restart, one event committed before interruption and a second event replayed after reconnection. CI must pass before this behavior is considered validated.

Known limitation: Supervisor's current duplicate check proves the latest committed record only. The Runtime's ordered stop-and-wait protocol plus HELLO high-water handshake avoids requesting older sequences. General multi-client deduplication, a persistent event index, cryptographic authentication and robust torn-tail repair remain separate work.


## 11. CI finding and correction

The restart test exposed a Windows file-open subtlety: opening the Supervisor journal with both `GENERIC_WRITE` and `FILE_APPEND_DATA` allowed writes to use the initial file pointer and overwrite the first record after restart. The Supervisor now opens the journal with `FILE_APPEND_DATA` only, so each persisted event is appended. The E2E test checks that the first event remains present and the second event is appended as sequence 2; the corrected test passed.
