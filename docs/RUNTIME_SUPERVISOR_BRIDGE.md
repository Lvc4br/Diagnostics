# Runtime → Supervisor bridge — experimental contract

**Status:** protocol v2 durable replay E2E passed in Windows x64 CI run [48855540832](https://github.com/Lvc4br/Diagnostics/actions/runs/48855540832). Still experimental, not production-ready.

## Purpose

After the Runtime has durably appended an event to its own local journal, its background persistence worker attempts to forward an independent copy to the configured local Supervisor. The application thread never performs named-pipe I/O.

## Public API

`diag_supervisor_configure(handle, pipe_name_utf8, pipe_name_size)`

- Windows-only in this prototype; other platforms return `DIAG_E_UNSUPPORTED_VERSION`.
- Must be called after `diag_initialize` and before the first `diag_emit_event`.
- Accepts only the local `\\\\.\\pipe\\Diagnostics.*` namespace.
- Does not launch or manage the Supervisor process; the host/deployment starts that separate process.
- The existing ABI version is unchanged; this is an additive experimental API. The ABI remains unfrozen.

## Event path

1. Host calls `diag_emit_event`; Runtime validates and copies the allowlisted event into its bounded queue.
2. Runtime worker appends the event to `events.bin` and calls the platform durability primitive.
3. Only after local persistence, the worker attempts a local Named Pipe connection.
4. A short-lived session performs HELLO/HELLO_ACK and one EVENT/ACK exchange.
5. Supervisor validates the frame and client SID, writes its independent journal and calls `FlushFileBuffers`.
6. Supervisor sends ACK; Runtime changes `supervisor_state` to NORMAL only after validating the ACK. Failed/unavailable IPC sets DEGRADED.
7. Runtime keeps a stable random installation identity in `runtime-instance.bin`; event identity is stable for a given installation/sequence. On restart, it scans the existing journal and streams events after the Supervisor's reported high-water mark, one at a time. It does not load the full journal into memory.\n8. The Runtime's local journal remains authoritative; Supervisor failure does not fail the host event call or undo local persistence.

## Bounded behavior

Connection discovery/retry and response polling have fixed deadlines. The work runs on the Runtime worker, not the host caller. Local queue capacity remains bounded. `diag_flush` confirms Runtime-local persistence only; it does not claim Supervisor acknowledgement. Query `diag_get_status` for the independent Supervisor state.

## Deliberate MVP limitations

- One connection/session per event. This keeps sequence handling simple but is less efficient than a persistent stream.
- Each short session carries one event at sequence 1; unique random GUIDs identify Runtime instance, session and event.
- Durable replay and sequence-aware Supervisor high-water recovery are now implemented in the branch, but require passing restart/fault-injection CI before being considered validated.
- The v2 protocol deduplicates the latest committed sequence after a lost ACK and reconstructs the high-water mark from the Supervisor journal. It does not yet provide a cryptographic session secret, message MAC or general historical deduplication index. CRC32 is accidental-corruption detection only.
- No Supervisor process launch, shutdown control, Manager transport, encryption or signature.
- A successful ACK proves the Supervisor's current local write/flush path returned success; it is not proof of backup, physical power-loss survival or central receipt.

## Validation gate

The Windows x64 end-to-end CTest now restarts Runtime and Supervisor, leaves a second event pending while Supervisor is offline, reopens Runtime against the same local journal, and verifies the Supervisor journal contains the two contiguous events exactly once. The restart/replay CTest passed in Windows x64 CI run [48855540832](https://github.com/Lvc4br/Diagnostics/actions/runs/48855540832). It verifies that the old journal record remains intact and the pending next event is appended exactly once after Runtime and Supervisor restart. Windows 7, x86, EGT machines and real storage failure remain separate gates.


## Protocol v2 changes

- Runtime identity is stable across process restarts and stored as a random 128-bit value in the Runtime data directory.
- Event sequence is the persistent Runtime journal sequence, not a per-connection counter.
- Event identity is stable for an installation/sequence pair.
- HELLO_ACK returns the Supervisor journal high-water sequence; Runtime resumes from the next sequence.
- Supervisor scans and validates its journal at startup, reconstructs the high-water sequence, rejects gaps and conflicting duplicate latest events, and re-ACKs a verified duplicate without appending another copy.
- The wire protocol version is now 2. Existing v1 Supervisor journals are not silently migrated; preserve them and use a fresh versioned data directory or a reviewed migration tool.
