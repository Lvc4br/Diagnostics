# Diagnostics Supervisor — Windows x64 MVP prototype

This is the first independent-process Supervisor transport prototype. It is intentionally separate from Runtime and stores an independent journal.

## Current behavior
- Windows named pipe, rejects remote clients;
- pipe DACL grants access only to the current Windows user SID;
- verifies the connected client process SID against the Supervisor's Windows token;
- accepts a versioned fixed-size HELLO followed by allowlisted EVENT frames;
- validates lengths, IDs, sequence, event code, severity and CRC32;
- appends the complete event frame to a separate journal;
- calls FlushFileBuffers before sending ACK;
- never launches, terminates, restarts, or controls the host process.

## Deliberate limitations
- Runtime does not yet connect to this Supervisor; the smoke client simulates the future bridge.
- Same-user SID validation is not a fresh per-session cryptographic secret handshake. Treat this as a local IPC prototype, not production authentication.
- One client/session per Supervisor process; restart/replay reconciliation, durable deduplication, quotas and full fault-injection are pending.
- Windows x64 CI only. Windows 7, x86, EGT hardware, real power-loss and filesystem guarantees are not yet validated.
- CRC32 detects accidental corruption, not malicious tampering.
- No Manager network transport.

Build through the root Runtime CMake project on Windows. CTest runs an end-to-end local pipe smoke test.
