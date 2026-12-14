"""Strict importer for the experimental Supervisor binary journal.

The importer accepts only the exact v2 fixed-size EVENT frame emitted by the
Windows Supervisor. It does not infer device identity from machine hardware.
"""
from __future__ import annotations

import secrets
import struct
import time
import uuid
import zlib
from typing import Any

FRAME = struct.Struct("<IHHI16s16sQ16sQIIIiQI")
MAGIC = 0x47535044
VERSION = 2
EVENT_TYPE = 3
MAX_FRAMES = 10_000
MAX_BYTES = 4 * 1024 * 1024
ALLOWED_EVENT_CODES = set(range(1, 8))
ALLOWED_SEVERITIES = {1, 2, 3, 4}


class SupervisorImportError(ValueError):
    """Raised when a Supervisor journal is not a valid complete v2 journal."""


def supervisor_journal_to_dossier(
    raw: bytes, *, device_id: str, created_utc: int | None = None
) -> dict[str, Any]:
    """Convert complete validated EVENT frames to a Manager dossier envelope."""
    if not isinstance(raw, bytes) or not raw or len(raw) > MAX_BYTES:
        raise SupervisorImportError("journal size outside allowed limit")
    if len(raw) % FRAME.size:
        raise SupervisorImportError("journal has a truncated or partial frame")
    count = len(raw) // FRAME.size
    if count == 0 or count > MAX_FRAMES:
        raise SupervisorImportError("journal event count outside allowed limit")
    try:
        normalized_device_id = str(uuid.UUID(device_id))
    except (ValueError, TypeError, AttributeError) as exc:
        raise SupervisorImportError("device_id must be a configured anonymous UUID") from exc

    events: list[dict[str, Any]] = []
    seen_events: set[bytes] = set()
    instance_id: bytes | None = None
    expected_sequence = 1
    for offset in range(0, len(raw), FRAME.size):
        frame_raw = raw[offset : offset + FRAME.size]
        (
            magic, version, frame_type, size, frame_instance, session_id, sequence,
            event_id, timestamp_ms, event_code, severity, operation_code,
            result_code, duration_ms, checksum,
        ) = FRAME.unpack(frame_raw)
        if magic != MAGIC or version != VERSION or frame_type != EVENT_TYPE or size != FRAME.size:
            raise SupervisorImportError("unsupported or invalid Supervisor frame header")
        if (zlib.crc32(frame_raw[:-4]) & 0xFFFFFFFF) != checksum:
            raise SupervisorImportError("Supervisor frame checksum mismatch")
        if not any(frame_instance) or not any(session_id) or not any(event_id):
            raise SupervisorImportError("Supervisor frame contains an empty identifier")
        if instance_id is None:
            instance_id = frame_instance
        elif frame_instance != instance_id:
            raise SupervisorImportError("journal mixes multiple Runtime instances")
        # A session ID identifies the IPC connection, not an individual event.
        # Many consecutive events are expected to share the same session ID.
        if sequence != expected_sequence:
            raise SupervisorImportError("non-contiguous Runtime sequence")
        expected_identity_tail = int.from_bytes(frame_instance[8:], "little") ^ sequence
        if event_id[:8] != frame_instance[:8] or event_id[8:] != struct.pack("<Q", expected_identity_tail):
            raise SupervisorImportError("event identity does not match Runtime sequence")
        if event_id in seen_events:
            raise SupervisorImportError("duplicate Supervisor event id")
        seen_events.add(event_id)
        expected_sequence += 1
        if timestamp_ms <= 0 or event_code not in ALLOWED_EVENT_CODES:
            raise SupervisorImportError("event timestamp or code is not allowlisted")
        if severity not in ALLOWED_SEVERITIES or operation_code > 9999:
            raise SupervisorImportError("event severity or operation code is invalid")
        if duration_ms > 2**63 - 1:
            raise SupervisorImportError("event duration out of range")
        events.append({
            "event_id": str(uuid.UUID(bytes=event_id)),
            "event_code": event_code,
            "severity": severity,
            "timestamp_utc": timestamp_ms // 1000,
            "operation_code": operation_code,
            "result_code": result_code,
            "duration_ms": duration_ms,
            # The Supervisor frame does not carry an end-to-end protection
            # snapshot. Do not infer NORMAL from the fact that it was received.
            "protection_state": "UNKNOWN",
        })

    return {
        "schema_version": 1,
        "package_id": secrets.token_urlsafe(18),
        "device_id": normalized_device_id,
        "created_utc": int(time.time()) if created_utc is None else int(created_utc),
        "protection_state": "UNKNOWN",
        "events": events,
    }
