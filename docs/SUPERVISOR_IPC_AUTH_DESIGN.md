# Supervisor IPC v3 — authentication and anti-replay design

**Status:** design proposal; not implemented. The current v2 bridge remains experimental and uses same-Windows-user SID validation plus CRC32. Do not claim cryptographic authentication until this design is implemented and tested.

## 1. Security objective and scope

Authenticate that the Runtime and Supervisor belong to the same authorized host-application instance, protect IPC frames against tampering and replay, and keep the secret out of command lines, environment variables, ordinary files and diagnostic journals.

The current event catalog contains only allowlisted technical metadata. This design does not encrypt local journals or make them safe to expose through broad filesystem permissions. Data-directory ACLs remain mandatory.

Threat model:
- Protect against another ordinary local process attempting to connect to the pipe, forge frames, alter event metadata or replay captured frames.
- Do not claim protection against local administrator, kernel compromise, debugger access to the host process, code injection into the host, or physical extraction of process memory.
- The same-user SID check remains a useful additional gate, not the cryptographic identity.

## 2. Options and trade-offs

| Option | Advantages | Disadvantages | Decision |
|---|---|---|---|
| Same-user SID + CRC32 (current v2) | Small, low CPU, straightforward, local-only | CRC32 is not authentication; any same-user process may be able to forge valid frames | Keep only as experimental fallback; never call it authenticated |
| HMAC-SHA-256 with per-launch secret (proposed) | Authenticates peer and frames; small overhead; no payload encryption required for the current allowlisted local IPC | Requires secure secret handoff, key lifecycle and per-frame MAC; does not hide content from a privileged local observer | **Preferred v3 design** |
| AES-256-GCM for every frame | Authentication plus confidentiality | More implementation/state complexity; nonce uniqueness and CNG/legacy OS compatibility need careful validation; local IPC content is already non-sensitive by allowlist | Defer unless threat model requires confidentiality |
| DPAPI-protected long-lived key file | Convenient restart behavior and Windows integration | Persistent key file becomes a high-value target; rotation/revocation and service identity complicate deployment | Reject for initial v3 |
| Secret in command line or environment | Simple to prototype | Exposed through process inspection, diagnostics and inherited environment; difficult to protect consistently | Reject |

The preferred approach is HMAC-SHA-256 using Windows CNG/BCrypt, with a fresh random secret for each Supervisor process launch and a fresh nonce for each IPC session. Do not implement cryptographic primitives manually. Windows 7 support of the exact CNG APIs and build/runtime dependencies is a separate compatibility gate.

## 3. Secret provisioning

The launcher/integrating application is the trust anchor. It generates a random 256-bit launch secret using the operating-system cryptographic random generator.

Preferred handoff:
1. Launcher creates an anonymous pipe with a read handle inherited only by the Supervisor child.
2. Launcher restricts inherited handles using an explicit process handle list where supported; command-line contains only the numeric handle value, never the secret.
3. Launcher writes exactly 32 secret bytes to the pipe and closes its copy.
4. Supervisor reads exactly 32 bytes, validates completion and closes the handle immediately.
5. The integrating host gives the same 32 bytes to Runtime through an additive, versioned C ABI configuration structure/function; Runtime copies the bytes into protected process memory and the caller securely clears its temporary buffer.
6. Supervisor and Runtime erase temporary buffers with the platform secure-zero primitive after key derivation and on shutdown.

The handoff is valid only when the launcher controls both the host Runtime configuration and Supervisor creation. A manually launched Supervisor without the trusted launcher must remain in unauthenticated/degraded mode and must not claim NORMAL protection.

Alternatives considered:
- Named-pipe secret handoff: rejected as the primary design because the same pipe namespace and same-user access model make accidental exposure easier.
- Command-line/environment: rejected.
- Persistent secret file: rejected for v3 due to lifecycle and ACL burden.

The exact C ABI shape, handle inheritance flags, process creation helper and Win7 support must be prototyped before freezing.

## 4. Mutual session handshake

Protocol version 3 adds:
- a fresh 128-bit session ID;
- a fresh 256-bit Supervisor challenge nonce;
- a 32-byte client proof;
- a 32-byte server proof;
- a 32-byte HMAC on every authenticated frame.

Handshake:
1. Runtime sends HELLO containing protocol v3, Runtime installation ID, session ID, supported capabilities and frame limits.
2. Supervisor validates pipe ACL, client process SID, version and identity; generates a cryptographically random challenge nonce.
3. Supervisor sends CHALLENGE with the nonce and its current journal high-water sequence.
4. Runtime derives the session key from the launch secret, challenge nonce, session ID and protocol-specific context using a reviewed HMAC-based derivation construction.
5. Runtime sends CLIENT_PROOF = HMAC-SHA-256(session key, domain label + protocol version + Runtime ID + session ID + challenge nonce + negotiated limits).
6. Supervisor verifies the proof in constant time and sends SERVER_PROOF = HMAC-SHA-256(session key, a different domain label + the complete handshake transcript + high-water sequence).
7. Runtime verifies SERVER_PROOF in constant time. Only then does the session become authenticated and protection status qualify for NORMAL.

Use distinct domain-separation labels for key derivation, client proof, server proof and event-frame MAC. Do not reuse one raw MAC value for different message purposes.

## 5. Authenticated event frames and anti-replay

Each EVENT MAC covers the canonical byte representation of:
- protocol version, message type and exact frame length;
- Runtime installation ID and session ID;
- persistent sequence and stable event ID;
- timestamp, allowlisted event code, severity, operation/result codes and duration;
- any flags/capability fields.

The receiver must reject:
- invalid or missing MAC;
- wrong session or Runtime identity;
- invalid protocol version/length;
- duplicate or out-of-order sequence outside the documented idempotent latest-event case;
- sequence gaps;
- invalid event IDs;
- unexpected message types or oversized frames.

The durable Supervisor journal high-water mark remains authoritative. A new session uses a fresh nonce and derived session key, so a captured frame from an older session fails MAC validation. Persistent sequence prevents a valid older event from being accepted as a new event. The latest-event duplicate path is idempotent only when the stored event identity and payload match exactly.

CRC32 may remain as a fast accidental-corruption check, but it never substitutes for HMAC.

## 6. Key lifecycle and failure behavior

- Launch secret: 32 random bytes, memory-only, per Supervisor process launch.
- Session key: derived independently for each authenticated session; never written to disk or logs.
- Rotate session key on every new connection/session.
- On Supervisor restart, launcher creates a new launch secret and configures both processes again. Runtime must not reuse a prior launch secret.
- Securely clear secret/key buffers on success, failure and shutdown.
- Do not persist the launch secret, session key, nonce-derived key or MAC key.
- Authentication failure sets Supervisor state DEGRADED/CRITICAL, records a structured allowlisted protection event where possible, and preserves Runtime local journal.
- No fallback from failed HMAC to unauthenticated v2 within the same session.
- If launcher cannot provide a secret, the host may continue local Runtime operation, but the independent Supervisor status must remain UNKNOWN/DEGRADED.

## 7. Required tests

1. Correct secret: mutual handshake succeeds.
2. Wrong secret on either side: handshake fails closed.
3. Missing/truncated/oversized secret handoff: no NORMAL status.
4. Replayed challenge or proof from a prior session: rejected.
5. Captured EVENT frame replayed in a fresh session: rejected due to session key/MAC.
6. Bit-flipped event field or MAC: rejected; no journal append or ACK.
7. Wrong Runtime identity, wrong process SID and wrong pipe name: rejected.
8. Valid event after handshake: journal flush then ACK.
9. Supervisor restart with new launch secret: re-authentication succeeds and durable high-water replay resumes.
10. Old secret after Supervisor restart: rejected.
11. Runtime/ Supervisor crash at each handshake and write/ACK boundary: local event retained; no false ACK.
12. Resource tests: bounded CPU, memory, handshake latency and event MAC latency on low-end Windows x64.
13. Compatibility gates: Windows 10/11, Windows Server targets, Windows 7 SP1 where CNG support permits; x86/x64 ABI and launcher parity.
14. Static analysis and dependency review; verify no secret appears in process arguments, environment, logs, journal, crash dossier or package metadata.

## 8. Implementation order

A. Prototype secure secret handoff with a minimal launcher and test harness; do not change the public ABI yet.
B. Verify CNG HMAC-SHA-256 and random generation availability on each supported Windows target.
C. Freeze canonical v3 frame encoding and transcript construction; add test vectors independent of the C++ implementation.
D. Add C ABI configuration for launch secret with explicit size/version/ownership rules.
E. Add mutual handshake, derived session key and per-frame HMAC.
F. Add replay/tamper/failure tests and verify all failures preserve local Runtime operation.
G. Only after v3 is stable, consider authenticated Manager transport. Do not expose a remote Manager listener before authentication, authorization, TLS and backup/retention controls are reviewed.

## 9. Non-goals

This design does not encrypt local journals, implement Manager TLS/RBAC, authorize local deletion, provide production key management for Windows Services, or prove protection against administrator-level compromise. It does not permit broad event capture or free-form application data.
