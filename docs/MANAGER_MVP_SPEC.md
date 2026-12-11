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
- no deletion is performed by Manager itself.

## 3. Dossier envelope v1
Required envelope fields: schema_version, package_id, device_id (random anonymous UUID), created_utc, protection_state, events.
Each event has exactly: event_id, event_code, severity, timestamp_utc, operation_code, result_code, duration_ms, protection_state.
The Manager rejects unknown fields, duplicate event IDs, unsupported event codes/severities, invalid types/ranges and oversized packages. No names, paths, free text, employee identifiers, engineering values, document content or credentials.

## 4. Deletion authorization gate
The authorization can be issued only if dossier schema and allowlist validation succeeded; received copy is stored; independent backup copy exists; both copies' SHA-256 values match the package hash; and the database records validated and backup-verified states.
The signed claims bind to the exact package ID/hash, schema version and backup ID. Verification repeats checks against current database state and both central copies. If Manager/backup is unavailable or any hash/state differs, the caller must retain the local copy. The caller may delete only the exact package whose hash matches the token. Manager does not delete files itself.

## 5. Security and durability limitations
- HMAC key is generated locally and stored in authorization.key; production requires OS ACL hardening, key rotation, protected key storage and audited identity.
- SHA-256 verifies integrity; HMAC authenticates Manager authorization relative to this local key. Neither encrypts package contents.
- SQLite/file fsync behavior is platform/filesystem dependent; physical power-loss and storage-controller behavior have not been tested.
- No remote listener, TLS, multi-user roles, project repository UI, central device registry, backup policy, restore test, retention engine or audit export.
- Local prototype is not a production Manager and does not establish ISO 9001 conformity or certification.

## 6. Next increments
1. Add secure authenticated transport and Manager service only after protocol/key lifecycle review.
2. Add project/device repository model and event classification catalogue.
3. Add independent backup policy, restore verification and auditable retention.
4. Add queue/priority UI for technical support.
5. Add integration tests from Runtime -> Supervisor -> Manager and verify deletion authorization end-to-end.