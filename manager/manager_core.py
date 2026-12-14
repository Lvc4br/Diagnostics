"""Offline Diagnostics Manager ingestion core (experimental).

Only allowlisted, structured diagnostic metadata is accepted. No network listener.
"""
from __future__ import annotations

import hashlib
from contextlib import closing
import hmac
import json
import os
import re
import secrets
import sqlite3
import time
import uuid
from pathlib import Path
from typing import Any

SCHEMA_VERSION = 1
MAX_PACKAGE_BYTES = 4 * 1024 * 1024
PACKAGE_RE = re.compile(r"^[A-Za-z0-9_-]{8,80}$")
PROJECT_KEY_RE = re.compile(r"^[a-z0-9][a-z0-9_-]{0,39}$")
OCCURRENCE_STATES = {"NEW", "ACKNOWLEDGED", "IN_PROGRESS", "RESOLVED"}
PRIORITY_BY_SEVERITY = {1: 10, 2: 30, 3: 70, 4: 100}
EVENT_CODES = set(range(1, 8))
SEVERITIES = {1, 2, 3, 4}
PROTECTION_STATES = {"NORMAL", "DEGRADED", "CRITICAL", "UNKNOWN"}


class ManagerError(ValueError):
    pass


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _canonical_json(value: Any) -> bytes:
    return json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode("ascii")


def _unique_object(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise ManagerError("duplicate JSON field")
        result[key] = value
    return result


def _valid_uuid_text(value: Any) -> bool:
    if not isinstance(value, str):
        return False
    try:
        return str(uuid.UUID(value)) == value
    except (ValueError, TypeError, AttributeError):
        return False


def validate_dossier(data: Any) -> dict[str, Any]:
    if not isinstance(data, dict) or set(data) != {
        "schema_version", "package_id", "device_id", "created_utc", "protection_state", "events"
    }:
        raise ManagerError("invalid dossier envelope")
    if type(data["schema_version"]) is not int or data["schema_version"] != SCHEMA_VERSION:
        raise ManagerError("unsupported schema version")
    if not isinstance(data["package_id"], str) or not PACKAGE_RE.fullmatch(data["package_id"]):
        raise ManagerError("invalid package id")
    if not _valid_uuid_text(data["device_id"]):
        raise ManagerError("invalid anonymous device id")
    if type(data["created_utc"]) is not int or not 0 < data["created_utc"] <= 2**63 - 1:
        raise ManagerError("invalid creation timestamp")
    if not isinstance(data["protection_state"], str) or data["protection_state"] not in PROTECTION_STATES:
        raise ManagerError("invalid protection state")
    events = data["events"]
    if not isinstance(events, list) or not events or len(events) > 10000:
        raise ManagerError("invalid event list")
    seen: set[str] = set()
    allowed = {"event_id", "event_code", "severity", "timestamp_utc", "operation_code",
               "result_code", "duration_ms", "protection_state"}
    for event in events:
        if not isinstance(event, dict) or set(event) != allowed:
            raise ManagerError("event contains missing or disallowed fields")
        event_id = event["event_id"]
        if not _valid_uuid_text(event_id) or event_id in seen:
            raise ManagerError("invalid or duplicate event id")
        seen.add(event_id)
        if (type(event["event_code"]) is not int or event["event_code"] not in EVENT_CODES or
                type(event["severity"]) is not int or event["severity"] not in SEVERITIES):
            raise ManagerError("event code or severity is not allowlisted")
        for key in ("timestamp_utc", "operation_code", "duration_ms"):
            if type(event[key]) is not int or event[key] < 0 or event[key] > 2**63 - 1:
                raise ManagerError(f"invalid {key}")
        if type(event["result_code"]) is not int or not -(2**31) <= event["result_code"] < 2**31:
            raise ManagerError("invalid result code")
        if event["operation_code"] > 9999 or event["duration_ms"] > 2**63 - 1:
            raise ManagerError("event value out of range")
        if (not isinstance(event["protection_state"], str) or
                event["protection_state"] not in PROTECTION_STATES):
            raise ManagerError("invalid event protection state")
    return data


class DiagnosticsManager:
    """Local Manager core. Authorization is bound to one exact package hash."""

    def __init__(self, root: str | Path):
        self.root = Path(root).resolve()
        self.incoming = self.root / "incoming"
        self.backups = self.root / "backups"
        self.db_path = self.root / "manager.sqlite3"
        self.key_path = self.root / "authorization.key"
        self.incoming.mkdir(parents=True, exist_ok=True)
        self.backups.mkdir(parents=True, exist_ok=True)
        if not self.key_path.exists():
            fd = os.open(self.key_path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
            with os.fdopen(fd, "wb") as key_file:
                key_file.write(secrets.token_bytes(32))
                key_file.flush()
                os.fsync(key_file.fileno())
        self._key = self.key_path.read_bytes()
        if len(self._key) != 32:
            raise ManagerError("authorization key is invalid")
        with closing(sqlite3.connect(self.db_path)) as db:
            db.execute("""CREATE TABLE IF NOT EXISTS packages (
                package_id TEXT PRIMARY KEY, schema_version INTEGER NOT NULL,
                package_sha256 TEXT NOT NULL, package_bytes INTEGER NOT NULL,
                backup_id TEXT NOT NULL, backup_sha256 TEXT NOT NULL,
                received_utc INTEGER NOT NULL, validation_state TEXT NOT NULL,
                backup_state TEXT NOT NULL
            )""")
            package_columns = {row[1] for row in db.execute("PRAGMA table_info(packages)")}
            if "project_id" not in package_columns:
                db.execute("ALTER TABLE packages ADD COLUMN project_id TEXT")
            if "device_id" not in package_columns:
                db.execute("ALTER TABLE packages ADD COLUMN device_id TEXT")
            db.execute("""CREATE TABLE IF NOT EXISTS projects (
                project_id TEXT PRIMARY KEY, project_key TEXT NOT NULL UNIQUE,
                display_name TEXT NOT NULL, created_utc INTEGER NOT NULL,
                state TEXT NOT NULL
            )""")
            db.execute("""CREATE TABLE IF NOT EXISTS devices (
                device_id TEXT NOT NULL, project_id TEXT NOT NULL,
                created_utc INTEGER NOT NULL, state TEXT NOT NULL,
                PRIMARY KEY(device_id, project_id)
            )""")
            device_columns = list(db.execute("PRAGMA table_info(devices)"))
            device_primary_key = [row[1] for row in sorted(device_columns, key=lambda row: row[5]) if row[5] > 0]
            if device_primary_key != ["device_id", "project_id"]:
                db.execute("ALTER TABLE devices RENAME TO devices_legacy")
                db.execute("""CREATE TABLE devices (
                    device_id TEXT NOT NULL, project_id TEXT NOT NULL,
                    created_utc INTEGER NOT NULL, state TEXT NOT NULL,
                    PRIMARY KEY(device_id, project_id)
                )""")
                db.execute("""INSERT OR IGNORE INTO devices
                    SELECT device_id, project_id, created_utc, state FROM devices_legacy""")
                db.execute("DROP TABLE devices_legacy")
            db.execute("""CREATE TABLE IF NOT EXISTS occurrences (
                occurrence_id TEXT PRIMARY KEY, project_id TEXT, device_id TEXT NOT NULL,
                package_id TEXT NOT NULL, event_id TEXT NOT NULL UNIQUE,
                event_code INTEGER NOT NULL, severity INTEGER NOT NULL,
                priority INTEGER NOT NULL, timestamp_utc INTEGER NOT NULL,
                protection_state TEXT NOT NULL, state TEXT NOT NULL,
                received_utc INTEGER NOT NULL
            )""")
            db.execute("""CREATE TABLE IF NOT EXISTS event_catalog (
                event_code INTEGER NOT NULL, catalog_version INTEGER NOT NULL,
                component TEXT NOT NULL, label TEXT NOT NULL,
                PRIMARY KEY(event_code, catalog_version)
            )""")
            catalog = [
                (1, 1, "application", "Aplicação iniciada"),
                (2, 1, "application", "Operação iniciada"),
                (3, 1, "application", "Operação concluída"),
                (4, 1, "application", "Aviso"),
                (5, 1, "application", "Erro"),
                (6, 1, "application", "Aplicação encerrada"),
                (7, 1, "application", "Falha fatal"),
            ]
            db.executemany("INSERT OR IGNORE INTO event_catalog VALUES (?, ?, ?, ?)", catalog)
            db.commit()

    def register_project(self, project_key: str, display_name: str) -> dict[str, Any]:
        if not isinstance(project_key, str) or not PROJECT_KEY_RE.fullmatch(project_key):
            raise ManagerError("invalid project key")
        if not isinstance(display_name, str) or not display_name.strip() or len(display_name.strip()) > 80:
            raise ManagerError("invalid project display name")
        if any(ord(char) < 32 for char in display_name):
            raise ManagerError("project display name contains control characters")
        project_id = str(uuid.uuid4())
        with closing(sqlite3.connect(self.db_path)) as db:
            try:
                db.execute("INSERT INTO projects VALUES (?, ?, ?, ?, 'ACTIVE')",
                           (project_id, project_key, display_name.strip(), int(time.time())))
                db.commit()
            except sqlite3.IntegrityError as exc:
                raise ManagerError("project key already exists") from exc
        return {"project_id": project_id, "project_key": project_key,
                "display_name": display_name.strip(), "state": "ACTIVE"}

    def list_projects(self) -> list[dict[str, Any]]:
        with closing(sqlite3.connect(self.db_path)) as db:
            db.row_factory = sqlite3.Row
            rows = db.execute("""SELECT project_id, project_key, display_name,
                created_utc, state FROM projects ORDER BY project_key""").fetchall()
        return [dict(row) for row in rows]

    def register_device(self, project_id: str, device_id: str) -> dict[str, Any]:
        try:
            normalized_device = str(uuid.UUID(device_id))
            normalized_project = str(uuid.UUID(project_id))
        except (ValueError, TypeError, AttributeError) as exc:
            raise ManagerError("project and device IDs must be UUIDs") from exc
        with closing(sqlite3.connect(self.db_path)) as db:
            if not db.execute("SELECT 1 FROM projects WHERE project_id=? AND state='ACTIVE'",
                              (normalized_project,)).fetchone():
                raise ManagerError("active project not found")
            existing = db.execute("SELECT 1 FROM devices WHERE device_id=? AND project_id=?",
                                  (normalized_device, normalized_project)).fetchone()
            if existing:
                return {"device_id": normalized_device, "project_id": normalized_project,
                        "state": "ACTIVE"}
            db.execute("INSERT INTO devices VALUES (?, ?, ?, 'ACTIVE')",
                       (normalized_device, normalized_project, int(time.time())))
            db.commit()
        return {"device_id": normalized_device, "project_id": normalized_project,
                "state": "ACTIVE"}

    def list_devices(self, project_id: str) -> list[dict[str, Any]]:
        try:
            normalized_project = str(uuid.UUID(project_id))
        except (ValueError, TypeError, AttributeError) as exc:
            raise ManagerError("project_id must be a UUID") from exc
        with closing(sqlite3.connect(self.db_path)) as db:
            db.row_factory = sqlite3.Row
            rows = db.execute("""SELECT device_id, project_id, created_utc, state
                FROM devices WHERE project_id=? ORDER BY created_utc, device_id""",
                (normalized_project,)).fetchall()
        return [dict(row) for row in rows]

    def ingest(self, dossier_path: str | Path, *, project_id: str | None = None) -> dict[str, Any]:
        source = Path(dossier_path)
        size = source.stat().st_size
        if size <= 0 or size > MAX_PACKAGE_BYTES:
            raise ManagerError("package size outside allowed limit")
        raw = source.read_bytes()
        try:
            dossier = validate_dossier(json.loads(raw.decode("utf-8"), object_pairs_hook=_unique_object))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise ManagerError("package is not valid UTF-8 JSON") from exc
        package_id = dossier["package_id"]
        if project_id is not None:
            try:
                project_id = str(uuid.UUID(project_id))
            except (ValueError, TypeError, AttributeError) as exc:
                raise ManagerError("project_id must be a UUID") from exc
            with closing(sqlite3.connect(self.db_path)) as db:
                registered = db.execute("""SELECT 1 FROM devices
                    WHERE device_id=? AND project_id=? AND state='ACTIVE'""",
                    (dossier["device_id"], project_id)).fetchone()
                if not registered:
                    raise ManagerError("device is not registered in the selected project")
        package_hash = hashlib.sha256(raw).hexdigest()
        stored = self.incoming / f"{package_id}.json"
        backup_id = str(uuid.uuid4())
        backup = self.backups / f"{backup_id}.json"
        if stored.exists():
            raise ManagerError("package id already exists")
        stored_created = False
        backup_created = False
        try:
            self._write_durable(stored, raw)
            stored_created = True
            self._write_durable(backup, raw)
            backup_created = True
            stored_hash, backup_hash = _sha256(stored), _sha256(backup)
            if not hmac.compare_digest(package_hash, stored_hash) or not hmac.compare_digest(package_hash, backup_hash):
                raise ManagerError("stored package or backup hash mismatch")
            with closing(sqlite3.connect(self.db_path)) as db:
                db.execute("""INSERT INTO packages
                    (package_id, schema_version, package_sha256, package_bytes, backup_id,
                     backup_sha256, received_utc, validation_state, backup_state, project_id, device_id)
                    VALUES (?, ?, ?, ?, ?, ?, ?, 'VALIDATED', 'BACKUP_VERIFIED', ?, ?)""",
                    (package_id, SCHEMA_VERSION, package_hash, size, backup_id, backup_hash,
                     int(time.time()), project_id, dossier["device_id"]))
                received_utc = int(time.time())
                occurrence_rows = []
                for event in dossier["events"]:
                    occurrence_rows.append((
                        str(uuid.uuid4()), project_id, dossier["device_id"], package_id,
                        event["event_id"], event["event_code"], event["severity"],
                        PRIORITY_BY_SEVERITY[event["severity"]], event["timestamp_utc"],
                        event["protection_state"], "NEW", received_utc,
                    ))
                db.executemany("""INSERT INTO occurrences VALUES
                    (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)""", occurrence_rows)
                db.commit()
        except sqlite3.IntegrityError as exc:
            if stored_created:
                stored.unlink(missing_ok=True)
            if backup_created:
                backup.unlink(missing_ok=True)
            raise ManagerError("package or event identifier already exists") from exc
        except Exception:
            if stored_created:
                stored.unlink(missing_ok=True)
            if backup_created:
                backup.unlink(missing_ok=True)
            raise
        return {"package_id": package_id, "package_sha256": package_hash,
                "backup_id": backup_id, "backup_sha256": backup_hash,
                "validation_state": "VALIDATED", "backup_state": "BACKUP_VERIFIED"}

    def ingest_supervisor_journal(self, journal_path: str | Path, *, device_id: str, project_id: str | None = None) -> dict[str, Any]:
        """Validate and ingest a complete Supervisor v2 binary journal offline."""
        from .supervisor_import import (
            MAX_BYTES, SupervisorImportError, supervisor_journal_to_dossier,
        )
        source = Path(journal_path)
        try:
            size = source.stat().st_size
            if size <= 0 or size > MAX_BYTES:
                raise ManagerError("Supervisor journal size outside allowed limit")
            raw = source.read_bytes()
            dossier = supervisor_journal_to_dossier(raw, device_id=device_id)
        except SupervisorImportError as exc:
            raise ManagerError(str(exc)) from exc
        encoded = _canonical_json(dossier)
        temporary = self.root / f".supervisor-import-{uuid.uuid4().hex}.json"
        try:
            self._write_durable(temporary, encoded)
            return self.ingest(temporary, project_id=project_id)
        finally:
            try:
                temporary.unlink()
            except FileNotFoundError:
                pass

    def list_occurrences(self, *, project_id: str | None = None,
                         state: str | None = None, limit: int = 100) -> list[dict[str, Any]]:
        if type(limit) is not int or not 1 <= limit <= 1000:
            raise ManagerError("occurrence limit must be between 1 and 1000")
        if state is not None and (not isinstance(state, str) or state not in OCCURRENCE_STATES):
            raise ManagerError("invalid occurrence state")
        clauses: list[str] = []
        params: list[Any] = []
        if project_id is not None:
            try:
                project_id = str(uuid.UUID(project_id))
            except (ValueError, TypeError, AttributeError) as exc:
                raise ManagerError("project_id must be a UUID") from exc
            clauses.append("project_id=?")
            params.append(project_id)
        if state is not None:
            clauses.append("state=?")
            params.append(state)
        where = (" WHERE " + " AND ".join(clauses)) if clauses else ""
        with closing(sqlite3.connect(self.db_path)) as db:
            db.row_factory = sqlite3.Row
            rows = db.execute("""SELECT o.occurrence_id, o.project_id, o.device_id, o.package_id,
                o.event_id, o.event_code, c.component, c.label AS event_label,
                o.severity, o.priority, o.timestamp_utc, o.protection_state,
                o.state, o.received_utc
                FROM occurrences AS o
                LEFT JOIN event_catalog AS c
                  ON c.event_code=o.event_code AND c.catalog_version=1""" +
                where.replace("project_id", "o.project_id").replace("state", "o.state") +
                " ORDER BY o.priority DESC, o.timestamp_utc DESC LIMIT ?",
                (*params, limit)).fetchall()
        return [dict(row) for row in rows]

    def update_occurrence_state(self, occurrence_id: str, state: str) -> None:
        if not isinstance(state, str) or state not in OCCURRENCE_STATES:
            raise ManagerError("invalid occurrence state")
        try:
            normalized_id = str(uuid.UUID(occurrence_id))
        except (ValueError, TypeError, AttributeError) as exc:
            raise ManagerError("occurrence_id must be a UUID") from exc
        with closing(sqlite3.connect(self.db_path)) as db:
            cursor = db.execute("UPDATE occurrences SET state=? WHERE occurrence_id=?",
                                (state, normalized_id))
            if cursor.rowcount != 1:
                raise ManagerError("occurrence not found")
            db.commit()

    def authorize_local_deletion(self, package_id: str) -> dict[str, Any]:
        with closing(sqlite3.connect(self.db_path)) as db:
            row = db.execute("""SELECT package_sha256, schema_version, backup_id, backup_sha256,
                validation_state, backup_state FROM packages WHERE package_id=?""", (package_id,)).fetchone()
        if not row:
            raise ManagerError("package not found")
        package_hash, schema_version, backup_id, backup_hash, validation, backup_state = row
        backup_path = self.backups / f"{backup_id}.json"
        stored_path = self.incoming / f"{package_id}.json"
        if validation != "VALIDATED" or backup_state != "BACKUP_VERIFIED" or not backup_path.is_file() or not stored_path.is_file():
            raise ManagerError("central validation or backup is not confirmed")
        if (not hmac.compare_digest(package_hash, _sha256(stored_path)) or
                not hmac.compare_digest(package_hash, _sha256(backup_path)) or
                not hmac.compare_digest(backup_hash, _sha256(backup_path))):
            raise ManagerError("stored package or backup integrity check failed")
        claims = {"package_id": package_id, "package_sha256": package_hash,
                  "schema_version": schema_version, "backup_id": backup_id,
                  "validation_state": validation, "backup_state": backup_state}
        signature = hmac.new(self._key, _canonical_json(claims), hashlib.sha256).hexdigest()
        return {"claims": claims, "hmac_sha256": signature}

    def verify_deletion_authorization(self, token: dict[str, Any], local_package: str | Path) -> bool:
        try:
            claims = token["claims"]
            expected = hmac.new(self._key, _canonical_json(claims), hashlib.sha256).hexdigest()
            if not hmac.compare_digest(expected, token["hmac_sha256"]):
                return False
            path = Path(local_package)
            if not path.is_file() or _sha256(path) != claims["package_sha256"]:
                return False
            with closing(sqlite3.connect(self.db_path)) as db:
                row = db.execute("""SELECT package_sha256, schema_version, backup_id, backup_sha256,
                    validation_state, backup_state FROM packages WHERE package_id=?""",
                    (claims["package_id"],)).fetchone()
            if not row:
                return False
            package_hash, schema_version, backup_id, backup_hash, validation, backup_state = row
            backup_path = self.backups / f"{backup_id}.json"
            stored_path = self.incoming / f"{claims['package_id']}.json"
            return (
                stored_path.is_file() and
                hmac.compare_digest(package_hash, _sha256(stored_path)) and
                package_hash == claims["package_sha256"] and
                schema_version == claims["schema_version"] and
                backup_id == claims["backup_id"] and
                validation == claims["validation_state"] == "VALIDATED" and
                backup_state == claims["backup_state"] == "BACKUP_VERIFIED" and
                backup_path.is_file() and
                hmac.compare_digest(package_hash, _sha256(backup_path)) and
                hmac.compare_digest(backup_hash, _sha256(backup_path))
            )
        except (KeyError, TypeError, OSError):
            return False

    @staticmethod
    def _write_durable(path: Path, raw: bytes) -> None:
        created = False
        try:
            stream = path.open("xb")
            created = True
            with stream:
                stream.write(raw)
                stream.flush()
                os.fsync(stream.fileno())
        except Exception:
            if created:
                path.unlink(missing_ok=True)
            raise
