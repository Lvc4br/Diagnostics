# Runtime → Supervisor bridge — experimental contract

**Status:** implementation added; Windows x64 CI pending. Not production-ready.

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
7. The Runtime's local journal remains authoritative; Supervisor failure does not fail the host event call or undo local persistence.

## Bounded behavior

Connection discovery/retry and response polling have fixed deadlines. The work runs on the Runtime worker, not the host caller. Local queue capacity remains bounded. `diag_flush` confirms Runtime-local persistence only; it does not claim Supervisor acknowledgement. Query `diag_get_status` for the independent Supervisor state.

## Deliberate MVP limitations

- One connection/session per event. This keeps sequence handling simple but is less efficient than a persistent stream.
- Each short session carries one event at sequence 1; unique random GUIDs identify Runtime instance, session and event.
- No durable replay queue or resend of previously unacknowledged events after process restart yet. Those events remain in the Runtime journal; no data is fabricated or deleted.
- No cryptographic session secret, message MAC, anti-replay persistence, deduplication across sessions/restarts, or journal reconciliation yet. CRC32 is accidental-corruption detection only.
- No Supervisor process launch, shutdown control, Manager transport, encryption or signature.
- A successful ACK proves the Supervisor's current local write/flush path returned success; it is not proof of backup, physical power-loss survival or central receipt.

## Validation gate

The Windows x64 end-to-end CTest launches the real Supervisor, initializes the Runtime, configures the pipe, emits one event, waits for Supervisor NORMAL, shuts down and checks the independent journal contains exactly one protocol frame. This CI test must pass before this bridge is marked validated. Windows 7, x86, EGT machines and real storage failure remain separate gates.
