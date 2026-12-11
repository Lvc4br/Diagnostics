# Diagnostics Manager — MVP specification

**Status:** local ingestion core implemented as experimental prototype; network/server layer not implemented.  
**Date:** 11/12/2026

## 1. Role and boundary
Manager is the administrative/technical-support component. It receives dossiers, validates their format and integrity, stores them by package/device/project context, maintains searchable metadata, creates verified backups and issues item-specific authorization for local deletion. It does not control the host application.

## 2. MVP scope implemented
- offline local storage using SQLite metadata plus package files;
- versioned JSON envelope with strict allowlist;
- package size limit (4 MiB) and event count limit (10,000);
- random package/device/event identifiers;
- rejection of unknown fields and free-form event text;
- SHA-256 verification of received copy and separate backup copy;
- HMAC-SHA256 authorization token bound to package ID, package hash, schema version, backup ID, validation state and backup state;
- authorization verification rechecks the local package, Manager's stored copy and backup copy against current database state;
- local project/device registry, versioned event catalogue and severity-prioritized occurrence queue;
- no deletion is performed by Manager itself.

## 3. Dossier envelope v1
Required envelope fields: schema_version, package_id, device_id (random anonymous UUID), created_utc, protection_state, events.
Each event has exactly: event_id, event_code, severity, timestamp_utc, operation_code, result_code, duration_ms, protection_state.
The Manager rejects unknown fields, duplicate event IDs, unsupported event codes/severities, invalid types/ranges and oversized packages. No names, paths, free text, employee identifiers, engineering values, document content or credentials.

## 4. Deletion authorization gate
The authorization can be issued only if dossier schema and allowlist validation succeeded; received copy is stored; independent backup copy exists; both copies' SHA-256 values match the package hash; and the database records validated and backup-verified states.
The signed claims bind to the exact package ID/hash, schema version and backup ID. Verification repeats checks against current database state and both central copies. If Manager/backup is unavailable or any hash/state differs, the caller must retain the local copy. The caller may delete only the exact package whose hash matches the token. Manager does not delete files itself.

## 5. Supervisor journal import (experimental)

The offline Manager core now exposes `ingest_supervisor_journal(path, device_id=...)`. It accepts only complete 104-byte v2 EVENT frames from the Supervisor journal and validates frame magic/version/type/size, CRC32, one Runtime instance per journal, unique session IDs, contiguous Runtime sequence and stable event identity, timestamp, allowlisted event code, severity and operation-code range. It rejects truncated, mixed-instance, duplicate-session and corrupted journals.

The caller supplies the installation's configured anonymous UUID as `device_id`; the importer does not derive a device identity from hardware, machine name, account or network. Package and event identifiers remain separate. The wire format does not contain a trustworthy end-to-end protection snapshot, so imported package/event protection state is `UNKNOWN`, not inferred as NORMAL. The resulting dossier enters the same strict JSON validation, SQLite registration, independent backup and SHA-256 verification pipeline as other Manager packages. Source Supervisor journals are never deleted.

This is offline file ingestion, not a live Runtime → Supervisor → Manager network connection. It does not authenticate the Supervisor journal cryptographically; CRC32 only detects accidental corruption.

## 6. Project, device and occurrence model (local MVP)

- Projects have a random UUID, unique short key and display label. Example keys may identify CIO, GED or another internal application/project.
- Devices have a configured random anonymous UUID and may be associated with multiple active projects; the same installation identity is not duplicated per project. The Manager does not derive identity from hardware, hostname, user account or network address.
- Project-associated package ingestion is accepted only when the supplied device UUID is already registered to that project. Unassigned ingestion remains possible for a general inbox.
- Each validated event becomes an occurrence linked to package, device and optional project. The initial versioned event catalogue maps codes 1–7 to generic lifecycle/operation/warning/error/fatal labels.
- The support queue sorts by severity-derived priority and event time. Initial states are NEW, ACKNOWLEDGED, IN_PROGRESS and RESOLVED. These are Manager workflow labels only; they do not send commands to or control the host application.
- This is a local data model and API, not yet the requested visual repository interface. Branch-like areas (Normal/Backup/Recurring), richer classification, user roles and audit trail remain future work.

## 7. Security and durability limitations
- HMAC key is generated locally and stored in authorization.key; production requires OS ACL hardening, key rotation, protected key storage and audited identity.
- SHA-256 verifies integrity; HMAC authenticates Manager authorization relative to this local key. Neither encrypts package contents.
- SQLite/file fsync behavior is platform/filesystem dependent; physical power-loss and storage-controller behavior have not been tested.
- No remote listener, TLS, multi-user roles, project repository UI, central device registry across Manager installations, backup policy, restore test, retention engine or audit export.
- Local prototype is not a production Manager and does not establish ISO 9001 conformity or certification.

## 8. Next increments
1. Add secure authenticated transport and Manager service only after protocol/key lifecycle review.
2. Add the visual project/device repository, branch-like areas, richer event catalogue and audit trail.
3. Add independent backup policy, restore verification and auditable retention.
4. Add queue/priority UI for technical support.
5. Add integration tests from Runtime -> Supervisor -> Manager and verify deletion authorization end-to-end.