# Diagnostics Manager — local ingestion MVP

This module is an experimental, offline-first Manager core. It is not a network server and does not accept remote connections.

## Responsibilities
- validate a versioned, allowlisted dossier envelope;
- import complete Supervisor v2 binary journals through a strict frame parser, then feed the resulting dossier through the same validation/backup pipeline;
- store the received package and its metadata in SQLite;
- register logical projects and anonymous installation/device IDs without deriving identity from hardware;
- organize imported events into a priority queue with a versioned initial event catalogue and controlled occurrence states;
- create a separate backup copy and verify its SHA-256;
- issue a per-package deletion authorization only after the stored copy and backup are durable and hash-verified;
- verify that authorization against the exact local package before a caller may delete it.

The Manager never deletes the Runtime's local dossier itself. The host application must verify the token and delete only the exact package it names. Missing/invalid token, mismatched hash, failed backup, or unavailable Manager means retain the local copy.

## Prototype limitations
- local filesystem only; no HTTP/TLS listener, remote identity, user/role model, or central multi-host deployment;
- local HMAC key protects authorization integrity but does not replace OS ACLs, key rotation, or a managed key vault;
- SQLite and filesystem durability guarantees must be validated on target storage;
- no personal data, machine names, paths, engineering values, free text, or document contents are accepted;
- this is not production-ready and does not claim ISO 9001 certification or conformity.

## Projects, devices and occurrence queue

The local database has a project registry, a device-to-project registry, a versioned event catalogue and an occurrence queue. Projects use an internal random UUID plus a unique short key (for example `cio` or `ged`). Devices use a configured anonymous UUID and can be associated with multiple active projects without duplicating the installation identity. Ingestion associated with a project is rejected unless the device is registered there. Occurrences are ordered by severity-derived priority and time; support states are `NEW`, `ACKNOWLEDGED`, `IN_PROGRESS` and `RESOLVED`. Updating an occurrence is administrative metadata only and never controls the host application.

## Import Supervisor journal

The offline core exposes `DiagnosticsManager.ingest_supervisor_journal(path, device_id=...)`. The caller must supply the installation's configured anonymous UUID; the importer does not derive identity from machine hardware. Only complete 104-byte v2 EVENT frames are accepted. CRC32, frame type/version/size, stable Runtime identity, contiguous sequence, stable event IDs, non-empty session IDs, event code and severity are checked. Multiple events may correctly share one IPC session ID. The event protection state is recorded as `UNKNOWN` because the wire frame does not prove an end-to-end protection snapshot. Successful import creates the ordinary Manager package and verified backup; it does not delete the source journal.

## Run tests
`python -m unittest discover -s manager/tests -v`


## CLI local

From the repository root:

```powershell
python -m manager.cli --root .\manager-data init
python -m manager.cli --root .\manager-data project add cio "CIO"
python -m manager.cli --root .\manager-data project list
python -m manager.cli --root .\manager-data device register <PROJECT_UUID> <ANONYMOUS_DEVICE_UUID>
python -m manager.cli --root .\manager-data queue --project-id <PROJECT_UUID>
```

Import a Supervisor journal after registering its installation ID to a project:

```powershell
python -m manager.cli --root .\manager-data ingest-supervisor <PATH_TO_SUPERVISOR_JOURNAL> --device-id <ANONYMOUS_DEVICE_UUID> --project-id <PROJECT_UUID>
```

The CLI is an offline technical preview, not the final Manager interface. It never deletes local journals. The `authorize-delete` command only prints a package-specific HMAC authorization token after the Manager rechecks stored and backup copies.
