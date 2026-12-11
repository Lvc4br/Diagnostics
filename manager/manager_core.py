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
import shutil
import sqlite3
import time
import uuid
from pathlib import Path
from typing import Any

SCHEMA_VERSION = 1
MAX_PACKAGE_BYTES = 4 * 1024 * 1024
ID_RE = re.compile(r"^[a-f0-9-]{36}$")
PACKAGE_RE = re.compile(r"^[A-Za-z0-9_-]{8,80}$")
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


def _fsync_file(path: Path) -> None:
    with path.open("rb") as stream:
        os.fsync(stream.fileno())


def _canonical_json(value: Any) -> bytes:
    return json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode("ascii")


def _unique_object(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise ManagerError("duplicate JSON field")
        result[key] = value
    return result


def validate_dossier(data: Any) -> dict[str, Any]:
    if not isinstance(data, dict) or set(data) != {
        "schema_version", "package_id", "device_id", "created_utc", "protection_state", "events"
    }:
        raise ManagerError("invalid dossier envelope")
    if data["schema_version"] != SCHEMA_VERSION:
        raise ManagerError("unsupported schema version")
    if not isinstance(data["package_id"], str) or not PACKAGE_RE.fullmatch(data["package_id"]):
        raise ManagerError("invalid package id")
    if not isinstance(data["device_id"], str) or not ID_RE.fullmatch(data["device_id"]):
        raise ManagerError("invalid anonymous device id")
    if not isinstance(data["created_utc"], int) or data["created_utc"] <= 0:
        raise ManagerError("invalid creation timestamp")
    if data["protection_state"] not in PROTECTION_STATES:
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
        if not isinstance(event_id, str) or not ID_RE.fullmatch(event_id) or event_id in seen:
            raise ManagerError("invalid or duplicate event id")
        seen.add(event_id)
        if event["event_code"] not in EVENT_CODES or event["severity"] not in SEVERITIES:
            raise ManagerError("event code or severity is not allowlisted")
        for key in ("timestamp_utc", "operation_code", "duration_ms"):
            if not isinstance(event[key], int) or event[key] < 0:
                raise ManagerError(f"invalid {key}")
        if not isinstance(event["result_code"], int) or not -(2**31) <= event["result_code"] < 2**31:
            raise ManagerError("invalid result code")
        if event["operation_code"] > 9999 or event["duration_ms"] > 2**63 - 1:
            raise ManagerError("event value out of range")
        if event["protection_state"] not in PROTECTION_STATES:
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
            db.commit()

    def ingest(self, dossier_path: str | Path) -> dict[str, Any]:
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
        package_hash = hashlib.sha256(raw).hexdigest()
        stored = self.incoming / f"{package_id}.json"
        backup_id = str(uuid.uuid4())
        backup = self.backups / f"{backup_id}.json"
        if stored.exists():
            raise ManagerError("package id already exists")
        self._write_durable(stored, raw)
        self._write_durable(backup, raw)
        stored_hash, backup_hash = _sha256(stored), _sha256(backup)
        if not hmac.compare_digest(package_hash, stored_hash) or not hmac.compare_digest(package_hash, backup_hash):
            raise ManagerError("stored package or backup hash mismatch")
        with closing(sqlite3.connect(self.db_path)) as db:
            db.execute("""INSERT INTO packages VALUES (?, ?, ?, ?, ?, ?, ?, 'VALIDATED', 'BACKUP_VERIFIED')""",
                       (package_id, SCHEMA_VERSION, package_hash, size, backup_id, backup_hash, int(time.time())))
            db.commit()
        return {"package_id": package_id, "package_sha256": package_hash,
                "backup_id": backup_id, "backup_sha256": backup_hash,
                "validation_state": "VALIDATED", "backup_state": "BACKUP_VERIFIED"}

    def ingest_supervisor_journal(self, journal_path: str | Path, *, device_id: str) -> dict[str, Any]:
        """Validate and ingest a complete Supervisor v1 binary journal offline."""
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
            return self.ingest(temporary)
        finally:
            try:
                temporary.unlink()
            except FileNotFoundError:
                pass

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
        with path.open("xb") as stream:
            stream.write(raw)
            stream.flush()
            os.fsync(stream.fileno())
