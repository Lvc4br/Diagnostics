# Diagnostics Supervisor — Windows x64 MVP prototype

This is the first independent-process Supervisor transport prototype. It is intentionally separate from Runtime and stores an independent journal.

## Current behavior
- Windows named pipe, rejects remote clients;
- pipe DACL grants access only to the current Windows user SID;
- verifies the connected client process SID against the Supervisor's Windows token;
- accepts protocol v2 HELLO/EVENT frames with stable Runtime identity, persistent event sequence and stable event identity;
- scans its journal at startup and reconstructs the durable high-water sequence;
- validates lengths, IDs, contiguous sequence, event code, severity and CRC32;
- appends the complete event frame to a separate journal;
- calls FlushFileBuffers before sending ACK;
- never launches, terminates, restarts, or controls the host process.

## Deliberate limitations
- Runtime now connects through its worker after local persistence and streams unacknowledged journal events after the Supervisor-reported high-water sequence.
- Same-user SID validation is not a fresh per-session cryptographic secret handshake. Treat this as a local IPC prototype, not production authentication.
- One connection/session per event. Runtime v2 replay and Supervisor high-water recovery are implemented in the current branch; latest restart/fault-injection CI is pending. Duplicate payload comparison currently covers only the latest committed sequence; a general historical deduplication index is not implemented.
- Windows x64 CI only. Windows 7, x86, EGT hardware, real power-loss and filesystem guarantees are not yet validated.
- CRC32 detects accidental corruption, not malicious tampering.
- No Manager network transport.

Build through the root Runtime CMake project on Windows. CTest runs an end-to-end local pipe smoke test.
