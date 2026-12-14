# Supervisor v3 bootstrap — architecture review

**Status:** experimental PID-verified Named Pipe bootstrap helper and smoke test are implemented. The helper is not yet integrated into Runtime production startup, and no IPC v3 authenticated frame protocol exists.

## 1. Finding: current v2 integration cannot be upgraded by adding HMAC alone

Inspection of the current branch found:

- The public C ABI exposes `diag_supervisor_configure(handle, pipe_name, size)`; the Runtime connects to a Supervisor that is already running.
- Runtime v2 sends HELLO/EVENT frames with CRC32 and receives HELLO_ACK/ACK with CRC32.
- The Supervisor executable currently accepts the pipe name and storage directory as command-line arguments.
- The public `diag_config` contains application ID and Runtime storage directory only; it has no secret/bootstrap lifecycle.
- There is no trusted process launcher that provisions the same per-launch secret to both Runtime and Supervisor.

Therefore, the existing configure/connect path has no secure way to provision a shared secret. Adding HMAC to the existing pipe exchange without changing process startup would either leave the secret undistributed or tempt an unsafe argv/environment/file workaround. Neither is acceptable.

## 2. Decision: Runtime-owned launch bootstrap for authenticated mode

For the first authenticated Windows Supervisor mode, the Runtime should own the launch lifecycle. The application integrator explicitly opts in and provides the absolute path to the matching Supervisor executable. Runtime then:

1. Generates a fresh 32-byte launch secret with `BCryptGenRandom(BCRYPT_USE_SYSTEM_PREFERRED_RNG)`.
2. Creates a random local bootstrap Named Pipe with a restrictive DACL for the current logon SID and `PIPE_REJECT_REMOTE_CLIENTS`.
3. Starts the Supervisor suspended with `CreateProcessW` and no inherited handles. The command line contains only the random pipe name and non-secret startup arguments.
4. Assigns the child to a Job Object with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`, then resumes it. The child cannot execute before Job containment is active.
5. Supervisor connects to the bootstrap pipe. Runtime verifies the connected client PID with `GetNamedPipeClientProcessId` and compares it with the PID returned by `CreateProcessW`.
6. Only after PID verification does Runtime send exactly 32 secret bytes over the connected local pipe. The secret is never passed in argv, environment variables, regular files or the diagnostic journal.
7. Supervisor reads the secret in memory, derives session keys, and clears the temporary secret buffer. Runtime retains only the minimum key material needed for the session.
8. The bootstrap channel is closed after the handoff/initial confirmation; Runtime then performs the v3 mutual handshake and only then marks the independent channel authenticated.

The pipe name and storage directory are not secrets and may remain command-line parameters. The secret is not. Standard output/error should be redirected to explicit non-sensitive handles (for example, NUL) or a separately designed bounded diagnostic channel; inherited process handles must be explicitly allowlisted.

## 3. API impact

Keep v2 API behavior unchanged for existing integrations. Authenticated mode requires a distinct opt-in API and explicit executable path, provisionally:

```c
diag_result diag_supervisor_start(
    diag_handle handle,
    const char* supervisor_executable_utf8,
    uint32_t executable_path_size,
    uint32_t startup_timeout_ms);
```

This is a proposal, not an approved/frozen ABI declaration. The final design must define:
- UTF-8 to UTF-16 conversion and absolute-path validation;
- executable version/ABI compatibility check before launch;
- storage-directory selection from the existing Runtime configuration;
- one Supervisor process per host application instance for MVP;
- bounded startup/handshake and shutdown behavior;
- restart behavior with a new launch secret and session;
- handle ownership and cleanup on every failure path;
- behavior when process creation is blocked by endpoint security or policy;
- whether the host integrator can supply a custom Supervisor launcher in restricted environments.

No implicit PATH search, current-working-directory search, or silent fallback to v2 is allowed for authenticated mode.

## 4. Secret-handoff threat boundaries

The helper avoids handle inheritance entirely. A random local Named Pipe, a current-user DACL, remote-client rejection and verification of the actual child PID bind the one-time secret handoff to the process created by Runtime. This is not protection against:
- local administrator/kernel compromise;
- code injection or debugger access inside the host Runtime process;
- a compromised Supervisor executable;
- same-user malware with sufficient process access to inspect/duplicate handles or memory;
- physical memory extraction.

The design must not claim protection against those actors. Process ACLs, image trust/signature policy, handle lifetime minimization and secure memory clearing are defense-in-depth items for review.

## 4.1 Child-process lifetime

The bootstrap helper prototype now creates a Windows Job Object with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`, creates the child suspended, assigns it to the Job before its first instruction executes, resumes it only after containment is active, and returns both process and Job handles to the caller.

The Runtime must retain the job handle for the entire Supervisor lifetime and close it during orderly shutdown. If the Runtime process crashes or exits and the job handle is closed by process teardown, Windows terminates the Supervisor child. If job creation, limit configuration or process assignment fails, the helper fails closed and does not leave a detached Supervisor.

This policy can reject launch in environments where the host process is already constrained by an incompatible Job Object policy (notably nested-job restrictions on older Windows versions). In that case, authenticated Supervisor mode is unavailable; do not launch an untracked child as a fallback. Validate this behavior on Windows 7 SP1 and supported Server/desktop configurations.

## 5. Failure behavior

- If RNG, ACL/pipe creation, process creation, Job assignment, child connection/PID verification, secret write/read, handshake or proof verification fails, authenticated Supervisor state is not established.
- Runtime continues local journaling if its own storage remains available; independent protection reports DEGRADED or UNKNOWN.
- No secret is written to fallback files, argv or environment.
- A Supervisor restart creates a new per-launch secret and a new authenticated session. It resumes from verified durable journal state; it does not reuse the previous secret.
- A timeout must terminate/close only the child process created by this Runtime instance, never the host process. Cleanup must be bounded and must not block the event-submission API.
- Runtime shutdown owns child lifecycle and must not orphan a process silently; if child termination cannot be confirmed, report degraded state and retain local data.

## 6. Compatibility and validation gates

The bootstrap depends on Windows process-creation, Named Pipe, ACL and CNG APIs. Validate on clean Windows 10/11 and supported Server images first. Windows 7 SP1 remains a separate compatibility gate; the presence of SDK macros or successful modern Windows CI does not establish Win7 support. x86 and x64 must each be built and exercised.

Required tests before integration:
- no unintended handles are inherited by the child; bootstrap pipe rejects remote clients and verifies the connecting PID;
- secret is absent from process command line, environment, files and logs; only the random bootstrap pipe name appears in argv;
- child receives exactly 32 bytes and rejects short/long/interrupted handoff;
- wrong/missing secret fails mutual authentication;
- process creation failure, child crash and timeout clean up handles and child process;
- unrelated same-user process cannot connect and authenticate without secret;
- restart uses a new secret/session and replays only pending durable events;
- host Runtime event submission remains bounded while launch/handshake fails.

## 7. Migration

- Existing v2 `diag_supervisor_configure` remains explicitly experimental and unauthenticated.
- New authenticated launch mode uses protocol v3 only.
- A v3-required connection rejects v2 and does not downgrade.
- Do not silently convert existing v2 users to authenticated mode; the integrator must ship the matching Supervisor executable and explicitly enable the new API.
- The CNG crypto module remains a standalone experiment until the launcher and handshake pass independent review and CI.
