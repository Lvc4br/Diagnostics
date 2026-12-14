# Supervisor IPC v3 — implementation contract and readiness review

**Status:** engineering contract for the next implementation increment. This document does not claim that v3 authentication is implemented. Protocol v2 remains experimental and is not cryptographically authenticated.

## 1. Decision

Proceed with a per-launch 256-bit secret, mutual authentication, HKDF-SHA-256 key derivation and HMAC-SHA-256 frame authentication, using Windows CNG for random generation and HMAC primitives.

Keep the current Windows user SID check, restrictive Named Pipe DACL and local-only pipe as additional controls. CRC32 may remain for accidental-corruption diagnostics, but it is not authentication.

Do not add encryption to local IPC in this increment. The event schema is allowlisted technical metadata; confidentiality of local journals and IPC is a separate filesystem/threat-model concern.

## 2. Trust bootstrap

A secret delivered only to the Supervisor cannot authenticate the Runtime. Both endpoints must receive the same launch secret through independently controlled, non-observable paths.

Supported bootstrap model for v3:

1. The host application's trusted Diagnostics bootstrap creates 32 random bytes using the operating-system CNG random generator.
2. The host bootstrap starts Supervisor with an explicitly inherited anonymous-pipe read handle. The secret is written through that pipe; it is never placed in argv, environment variables, ordinary files, logs or diagnostic records.
3. The host bootstrap supplies the same 32 bytes directly to the in-process Runtime through a versioned, size-checked configuration API. Runtime copies the bytes before the caller clears its temporary buffer.
4. Supervisor reads exactly 32 bytes, closes the inherited handle and clears its temporary buffer. Runtime and Supervisor clear launch-secret and derived-key buffers on all exits.
5. If the application cannot provide this bootstrap, Runtime may continue local journaling, but the independent Supervisor channel is unavailable and protection must be DEGRADED or UNKNOWN. There is no silent v2 fallback.

The bootstrap is part of the SDK integration surface and must be designed as a first-class component. It is not acceptable to assume that an arbitrary already-running application can securely pass a secret to an independently launched process after the fact.

Use an explicit inherited-handle allowlist with STARTUPINFOEX and PROC_THREAD_ATTRIBUTE_HANDLE_LIST where supported. The implementation must verify the minimum Windows version for this API and fail closed if required handle restriction is unavailable. Do not substitute command-line or environment transport on older Windows versions.

## 3. Cryptographic construction

Use only reviewed standard constructions:

- Randomness: BCryptGenRandom with the system-preferred RNG.
- HMAC primitive: Windows CNG BCrypt with SHA-256 and the HMAC flag.
- KDF: HKDF-SHA-256 as specified in RFC 5869, using CNG HMAC as the primitive. Include independent known-answer test vectors.
- Comparison: constant-time comparison for proof and MAC values.
- Memory clearing: SecureZeroMemory (or reviewed platform equivalent) for secret buffers.

Do not implement SHA-256 or HMAC manually. Do not invent a custom KDF.

### 3.1 Inputs and key schedule

- IKM: 32-byte launch secret.
- Salt: 32-byte fresh Supervisor challenge nonce.
- Context: fixed ASCII domain label Diagnostics/IPC/v3, protocol version, Runtime installation ID, fresh 128-bit session ID and negotiated frame limits, encoded in the canonical wire format.
- HKDF output: 64 bytes.
- First 32 bytes: Runtime-to-Supervisor key (K_R2S).
- Last 32 bytes: Supervisor-to-Runtime key (K_S2R).

Use distinct fixed ASCII domain labels for key derivation, client proof, server proof and event/ACK frame MAC. Bind the complete negotiated transcript to both proofs. Freeze the key schedule and transcript encoding in test vectors before integrating endpoints.

The launch secret is per Supervisor process launch. The challenge and session ID are fresh for each connection. Never persist the launch secret, nonce-derived key, proof or frame MAC.

## 4. Handshake state machine

Protocol v3 must not accept v2 frames as a fallback.

1. HELLO: Runtime sends protocol v3, Runtime ID, fresh session ID, supported capabilities and maximum frame size.
2. CHALLENGE: Supervisor validates the local pipe and client SID, creates a fresh 32-byte challenge nonce, and sends the nonce, durable journal high-water mark and selected limits.
3. CLIENT_PROOF: Runtime derives directional keys and sends HMAC-SHA-256 under K_R2S over the canonical HELLO + CHALLENGE transcript and client-proof domain label.
4. SERVER_PROOF: Supervisor verifies CLIENT_PROOF in constant time and responds with HMAC-SHA-256 under K_S2R over the same transcript, the client proof and server-proof domain label.
5. AUTHENTICATED: Runtime verifies SERVER_PROOF in constant time. Neither side may process EVENT, ACK or STATUS as trusted traffic before this state.

A malformed, truncated, oversized, timed-out or failed handshake closes the session, clears temporary secrets and leaves local Runtime journaling available. No failed handshake may produce a successful persistence ACK or NORMAL protection state.

## 5. Canonical frame authentication and replay controls

All v3 wire fields must have a fixed width, byte order and documented offset. Do not MAC native C++ structs whose padding or layout can vary by compiler. Serialize fields explicitly into a bounded byte buffer.

Every authenticated frame includes protocol version, message type, exact encoded length, Runtime ID, session ID, per-direction IPC counter and payload. HMAC covers the exact canonical bytes preceding the MAC field, including identity, sequence, length and payload fields.

- Runtime-to-Supervisor frames use K_R2S.
- Supervisor-to-Runtime frames use K_S2R.
- Each direction maintains an independent monotonically increasing IPC counter starting at 1 after authentication.
- Reject counter gaps, duplicates and out-of-order frames within a session. Do not wrap counters.
- Durable event sequence remains separate from IPC counter. Event sequence is persistent across Runtime restarts; IPC counters are session-scoped.
- ACK authenticates event ID, persistent event sequence, session ID and Supervisor durable high-water mark.
- A retry after reconnect uses a new session/key/counter but the same persistent event ID and sequence. Supervisor may accept it only as an exact duplicate of an already committed event; it must never append a second copy or ACK a different payload.
- Historical deduplication must cover all committed event IDs/sequences, not only the most recent journal record, before protocol completion.

CRC32 may remain as an early accidental-corruption check. HMAC verification is mandatory regardless of CRC result.

## 6. Versioning and downgrade behavior

- v3 uses a distinct protocol version and message type set.
- A v3-required Runtime rejects v2 HELLO_ACK or v2 frames.
- A v2 Runtime never interprets a v3 handshake as v2.
- No automatic fallback after authentication failure.
- Any temporary compatibility mode must be explicitly configured, visibly report DEGRADED/UNKNOWN, and be removed before production. Prefer separate experimental v2 and v3 builds during migration.

## 7. Required independent tests

### Cryptographic known-answer tests
- HKDF-SHA-256 RFC 5869 known-answer vectors.
- HMAC-SHA-256 known-answer vectors.
- Constant-time comparison behavior review.
- Random nonce generation failure and all-zero test handling.

### Handshake and identity
- Correct secret succeeds.
- Wrong secret on either endpoint fails closed.
- Missing, short, long or interrupted secret handoff fails closed.
- Prior-session challenge/proof replay fails.
- Reflected CLIENT_PROOF used as SERVER_PROOF fails.
- Altered transcript, negotiated limit, Runtime ID or session ID fails.
- Same-user unrelated process with a valid pipe name but no secret fails.
- v2 downgrade and mixed-version traffic fail.

### Frame and journal
- Alter each authenticated field and MAC independently; no append and no ACK.
- Replay, duplicate, gap, reordering, counter wrap and wrong-direction MAC fail.
- Exact event retry after lost ACK and reconnect is idempotent.
- Historical duplicate with altered payload fails.
- Journal remains unchanged for every rejected frame.
- Supervisor restart creates a new launch secret/session and resumes only from verified durable state.

### Failure isolation and resource bounds
- Terminate either process at each handshake, append, flush and ACK boundary.
- Runtime local journal remains available if Supervisor is absent or fails.
- No indefinite wait on host event-submission path.
- Bound handshake time, frame size, queue memory, CPU and per-event MAC latency.
- Verify secret bytes do not appear in argv, environment, files, journals, logs, crash dossiers or workflow artifacts.

## 8. Windows compatibility gates

CNG availability does not by itself prove the full design works on Windows 7. Validate every required API and process-creation flag on clean target images.

Required matrix:
- Windows 10 and Windows 11 x64;
- supported Windows Server versions x64;
- Windows 7 SP1 x64 only if all required APIs, SDK declarations, CNG providers and process-creation flags are verified;
- x86 and x64 builds independently.

If secure inherited-handle restrictions cannot be provided on a target OS, do not weaken secret transport. Mark that OS unsupported for authenticated Supervisor mode until an equally strong reviewed bootstrap exists.

## 9. Implementation sequence and exit criteria

1. Freeze explicit wire encoding and HKDF/HMAC test vectors.
2. Build a standalone CNG crypto module with no Runtime/Supervisor protocol changes.
3. Build and test launcher secret handoff independently.
4. Add versioned Runtime configuration for launch secret and bootstrap lifecycle.
5. Implement mutual handshake and directional frame MACs.
6. Add per-session IPC counters and historical event deduplication.
7. Run tamper, replay, restart, failure-isolation and resource tests.
8. Validate Windows target matrix and inspect shipped dependencies.
9. Update security report only with measured results.

Exit criteria: no v3 session reaches AUTHENTICATED without mutual proof; no invalid/replayed frame changes the journal or receives ACK; host event submission remains bounded and local journaling works when Supervisor fails; test vectors pass independently; secret-handling review finds no unintended persistence or exposure.

## 10. Explicit non-claims

This contract does not prove protection against local administrator/kernel compromise, injected code inside the host process, debugger access to process memory, or physical extraction of secrets. It does not encrypt journals, implement remote Manager TLS/RBAC, authorize local deletion, or prove Windows 7/x86 compatibility. No production-readiness claim is permitted until exit criteria and deployment validation are complete.
