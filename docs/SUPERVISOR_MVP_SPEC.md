# Supervisor MVP — technical specification

**Status:** design baseline for the next implementation increment  
**Date:** 11/12/2026  
**Target:** Windows x64 experimental MVP; Windows 7, x86 and EGT hardware remain separate compatibility gates.

## 1. Purpose and boundary

The Supervisor is an independent process that receives a second copy of selected Runtime events and persists that copy independently. It improves evidence preservation when the host process or Runtime fails.

It is not an application manager:
- it must not restart, terminate, suspend, repair or control the host application;
- it must not make business or engineering decisions;
- it must not block the host waiting indefinitely;
- it must not require network or Manager availability.

The Runtime remains responsible for its local journal. The Supervisor owns a separate journal. No shared journal file and no shared write handle.

## 2. MVP deployment decision

**MVP choice: one Supervisor process per host application instance.**

Advantages:
- isolation of queues, sequence spaces, files and failure domains;
- simpler ownership and reconciliation;
- easier proof that one host cannot consume another host's diagnostics quota.

Costs:
- more process memory and handles when many applications are open;
- more process startup overhead.

A shared Supervisor could reduce overhead but introduces multiplexing, authorization, fairness and cross-application isolation requirements. It is deferred until measurements justify it. This is a provisional MVP decision, not a final product-wide commitment.

The Supervisor is a normal user process, not a Windows Service in v1. The application integrator/launcher is responsible for starting it. Runtime does not spawn or control the host. If Supervisor cannot start, Runtime remains locally functional and marks protection as degraded/unknown.

## 3. Process topology

- Host process loads Diagnostics Runtime.
- A separate Supervisor process is started for that host instance.
- Runtime writes each accepted event to its local journal first.
- Runtime forwards an allowlisted, bounded event frame to Supervisor asynchronously.
- Supervisor validates and writes the frame to its own journal.
- Supervisor sends an ACK only after the configured durable-write operation succeeds.
- Runtime records the ACK state; no ACK means the independent copy is unconfirmed.

No network transport is included in this MVP.

## 4. IPC contract

**Windows transport:** named pipe, local-only.

The implementation must use:
- a non-predictable per-session pipe name;
- an explicit restrictive DACL (at minimum, the launching user/session; no broad Everyone access);
- an authenticated handshake bound to a fresh per-session secret supplied by the trusted launcher;
- protocol version and maximum frame size;
- request/response deadlines and bounded retries;
- explicit connection/session identifiers.

The secret must not be logged. The design must avoid putting long-lived secrets in persistent configuration. Command-line/environment delivery is a prototype option only; the final handoff mechanism must be reviewed for same-user process visibility before production use.

### Frame fields

Every frame carries:
- protocol version;
- message type;
- frame length;
- application instance ID (random, non-identifying);
- session ID;
- monotonically increasing sequence number for that Runtime session;
- event ID;
- event timestamp;
- allowlisted event code and severity;
- operation/result codes and duration where applicable;
- integrity check over the frame.

No free-form strings, employee identifiers, machine names, file paths, table values, engineering content, credentials or personal data.

### Message types

1. HELLO — protocol and session negotiation.
2. HELLO_ACK — accepted protocol/session or explicit rejection.
3. EVENT — one validated diagnostic event.
4. ACK — event ID and sequence durably persisted by Supervisor.
5. STATUS — bounded health/capacity status.
6. PING / PONG — connection liveness.
7. CLOSE / CLOSE_ACK — orderly session closure.

Unknown versions/types, oversized frames, invalid codes, invalid integrity, duplicate/replayed IDs and invalid sequence transitions are rejected and recorded as protection incidents where possible.

## 5. Persistence and ACK semantics

- Runtime's local journal remains the primary local record.
- Supervisor stores a physically separate copy under a separate per-instance directory.
- ACK is issued only after Supervisor has validated the frame and completed its durable persistence operation.
- Queue acceptance in memory is never equivalent to durable ACK.
- If write, flush or storage validation fails, no success ACK is sent.
- Runtime must retain its own event and mark independent preservation as unconfirmed.
- Repeated delivery is idempotent by application instance ID, session ID, sequence and event ID.
- A duplicate of an already persisted event may receive the original ACK after verifying the stored record.
- Sequence gaps are recorded; missing events are never fabricated.
- Reconnection resumes from the last confirmed sequence, with bounded replay from Runtime's local journal.

Exact Windows durability guarantees must be tested on supported filesystems and hardware; FlushFileBuffers is a requested primitive, not a universal guarantee against every physical failure or controller cache behavior.

## 6. Resource and failure behavior

- IPC writes are asynchronous from the host's main path.
- Runtime queue is bounded; overflow must be visible in status and represented by a loss/gap record if persistence allows.
- Supervisor has explicit memory, CPU, queue and disk quotas.
- Idle behavior is adaptive, but receiving, validation and preservation remain active while protection is NORMAL.
- Nonessential maintenance is interruptible and resumable.
- No infinite wait, busy loop or unbounded retry.
- Supervisor crash must not terminate or block the host.
- If Supervisor is absent, disconnected, overloaded or unable to persist, status is DEGRADED or UNKNOWN; Runtime continues local persistence.
- If Runtime is absent or fails, Supervisor preserves only what it already durably received; it must not invent missing context.

## 7. Integrity and reconciliation

Each record contains stable IDs, sequence, timestamp, schema version and integrity metadata. The two journals are reconciled by IDs and sequence, not by timestamp alone.

Reconciliation outcomes:
- same event in both journals and matching integrity: confirmed independent copy;
- local-only event: not independently confirmed;
- Supervisor-only event: preserve and investigate; do not delete;
- same ID with different content: integrity conflict;
- sequence gap: evidence gap;
- truncated/corrupt tail: quarantine original, recover only a verified prefix, preserve the damaged original byte-for-byte.

No local event is deleted because it was sent to Supervisor. Deletion policy remains a later Manager/backup authorization gate.

## 8. Security requirements

- least privilege; no elevation required for the MVP;
- restrictive named-pipe DACL;
- per-session authentication and anti-replay;
- strict message validation and size limits;
- no secrets or diagnostic payloads in ordinary logs;
- separate data directories and access controls;
- no outbound network traffic;
- fail closed for invalid IPC while preserving Runtime local operation.

Cryptographic primitive selection, secret provisioning, Windows 7 support and key lifecycle remain explicit design reviews before production.

## 9. Acceptance tests

The MVP is not complete until CI covers:

1. Supervisor starts and authenticates Runtime.
2. Runtime local persistence succeeds when Supervisor is absent.
3. Event is ACKed only after independent durable persistence.
4. Supervisor stops before write: no false ACK; local copy remains.
5. Supervisor stops after persistence but before ACK: replay is idempotent.
6. Duplicate, replayed, malformed, oversized and out-of-order frames are rejected safely.
7. Sequence gap is visible and no event is fabricated.
8. Disk full, access denied, write failure and flush failure do not crash the host.
9. Runtime crash leaves Supervisor's already-ACKed copy intact.
10. Supervisor crash leaves Runtime local journal intact.
11. Manager/network absence has no effect on local Runtime/Supervisor operation.
12. CPU, memory, queue, disk and host-call latency remain within measured budgets on representative low-end hardware.

CI fault injection is not proof of real power-loss durability. Physical interruption tests and EGT hardware validation remain separate.

## 10. Implementation order

1. Freeze the frame schema and version negotiation.
2. Implement a Windows x64 named-pipe transport library and standalone Supervisor process.
3. Implement independent journal writer and durable ACK.
4. Add Runtime bridge with bounded asynchronous queue and reconnect/replay.
5. Add fault-injection and multiprocess CI.
6. Measure overhead and compare per-instance versus shared Supervisor before changing the deployment decision.
7. Validate Windows 7 SP1, x86 and EGT hardware only after the modern Windows x64 path is stable.

## 11. Explicit non-goals for MVP

No Manager, remote transmission, central backup, deletion authorization, GUI, Windows Service, automatic host restart, self-healing, business telemetry or broad event capture.


## 12. Implementation status — 11/12/2026

A first Windows-only prototype now exists under supervisor/ and is built by the root CMake project:
- diagnostics_supervisor: local named-pipe server;
- supervisor_smoke: launches the server, negotiates HELLO, sends one allowlisted event, receives ACK and checks the separate journal;
- current-user SID DACL, remote-client rejection and client process SID verification via GetNamedPipeClientProcessId;
- independent append-only journal; ACK only after WriteFile and FlushFileBuffers succeed;
- fixed-size versioned frame with CRC32, application/session IDs, sequence and event ID.

This is a protocol proof-of-concept, not completion of the full spec. The Runtime does not yet implement the bridge. The current authentication is same-Windows-user SID validation, not the fresh per-session cryptographic secret handshake in section 4. Replay/deduplication across restarts, quotas, reconciliation, corruption recovery, queueing, timing budgets and fault injection remain pending. CRC32 is not cryptographic authentication. Do not deploy in production.

CI is being expanded to build and run the Windows x64 pipe smoke test and the Manager core tests on Windows/Ubuntu. Compatibility beyond the current GitHub runners is not established.


## 13. Runtime bridge implementation update — 11/12/2026

The Runtime now exposes the additive experimental C ABI function `diag_supervisor_configure`. The host configures a local Diagnostics Named Pipe after initialization and before emitting events. The Runtime persistence worker appends the event to its own journal first, then performs a bounded local IPC exchange. The application caller does not perform IPC.

The MVP uses one short-lived HELLO/EVENT session per event (sequence 1 per session), with GUIDs for Runtime instance, session and event. A validated Supervisor ACK changes the Runtime status to NORMAL; connection/ACK failure marks it DEGRADED. `diag_flush` still confirms Runtime-local persistence only.

The end-to-end CTest starts the actual Supervisor process, configures Runtime, emits one event, waits for Supervisor acknowledgement, shuts down and checks the independent journal. CI run [48846637142](https://github.com/Lvc4br/Diagnostics/actions/runs/48846637142) passed Windows x64 and Ubuntu x64. The Windows job included the Runtime → Supervisor end-to-end test; Ubuntu validated the portable Runtime SDK build/tests and package. The Supervisor remains Windows-only. The later run [48847050368](https://github.com/Lvc4br/Diagnostics/actions/runs/48847050368) also completed the Windows Test, installed-package, consumer and ZIP steps successfully; the final job completion status was still updating when this note was written.

This bridge is still experimental. It does not replay previously unacknowledged events after process restart, has no cryptographic session secret or message MAC, no persistent anti-replay/deduplication, and no journal reconciliation. Each event opens a new pipe session, which is simple but inefficient. Windows 7, x86 Runtime and EGT hardware remain unvalidated.
