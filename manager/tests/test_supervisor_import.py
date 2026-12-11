import struct
import tempfile
import unittest
import uuid
import zlib
from pathlib import Path

from manager.manager_core import DiagnosticsManager, ManagerError
from manager.supervisor_import import (
    FRAME, EVENT_TYPE, MAGIC, VERSION, SupervisorImportError,
    supervisor_journal_to_dossier,
)


def frame(*, instance=None, session=None, event=None, sequence=1, code=1, timestamp=1797000000123):
    instance = instance or uuid.uuid4().bytes
    session = session or uuid.uuid4().bytes
    event = event or instance[:8] + struct.pack("<Q", int.from_bytes(instance[8:], "little") ^ sequence)
    raw = FRAME.pack(
        MAGIC, VERSION, EVENT_TYPE, FRAME.size, instance, session, sequence, event,
        timestamp, code, 1, 0, 0, 0, 0,
    )
    return raw[:-4] + struct.pack("<I", zlib.crc32(raw[:-4]) & 0xFFFFFFFF)


class SupervisorImportTests(unittest.TestCase):
    def test_imports_complete_frame_and_preserves_unknown_protection_state(self):
        device_id = str(uuid.uuid4())
        dossier = supervisor_journal_to_dossier(
            frame(), device_id=device_id, created_utc=1797000000
        )
        self.assertEqual(dossier["device_id"], device_id)
        self.assertEqual(dossier["protection_state"], "UNKNOWN")
        self.assertEqual(len(dossier["events"]), 1)
        self.assertEqual(dossier["events"][0]["timestamp_utc"], 1797000000)
        self.assertEqual(dossier["events"][0]["protection_state"], "UNKNOWN")

    def test_rejects_truncated_or_corrupted_frames(self):
        with self.assertRaises(SupervisorImportError):
            supervisor_journal_to_dossier(frame()[:-1], device_id=str(uuid.uuid4()))
        damaged = bytearray(frame())
        damaged[40] ^= 0x01
        with self.assertRaises(SupervisorImportError):
            supervisor_journal_to_dossier(bytes(damaged), device_id=str(uuid.uuid4()))

    def test_rejects_duplicate_session_and_mixed_runtime_instances(self):
        instance = uuid.uuid4().bytes
        session = uuid.uuid4().bytes
        with self.assertRaises(SupervisorImportError):
            supervisor_journal_to_dossier(
                frame(instance=instance, session=session, sequence=1) +
                frame(instance=instance, session=session, sequence=2),
                device_id=str(uuid.uuid4()),
            )
        with self.assertRaises(SupervisorImportError):
            supervisor_journal_to_dossier(
                frame(instance=uuid.uuid4().bytes, sequence=1) +
                frame(instance=uuid.uuid4().bytes, sequence=2),
                device_id=str(uuid.uuid4()),
            )

    def test_imports_multiple_events_with_contiguous_runtime_sequences(self):
        instance = uuid.uuid4().bytes
        journal = (
            frame(instance=instance, sequence=1, code=1) +
            frame(instance=instance, sequence=2, code=7) +
            frame(instance=instance, sequence=3, code=6)
        )
        dossier = supervisor_journal_to_dossier(journal, device_id=str(uuid.uuid4()))
        self.assertEqual([event["event_code"] for event in dossier["events"]], [1, 7, 6])
        self.assertEqual(len({event["event_id"] for event in dossier["events"]}), 3)

    def test_rejects_sequence_gaps_and_unstable_event_identity(self):
        instance = uuid.uuid4().bytes
        with self.assertRaises(SupervisorImportError):
            supervisor_journal_to_dossier(
                frame(instance=instance, sequence=1) +
                frame(instance=instance, sequence=3),
                device_id=str(uuid.uuid4()),
            )
        with self.assertRaises(SupervisorImportError):
            supervisor_journal_to_dossier(
                frame(instance=instance, sequence=1, event=uuid.uuid4().bytes),
                device_id=str(uuid.uuid4()),
            )

    def test_rejects_unallowlisted_event_and_invalid_device_identity(self):
        with self.assertRaises(SupervisorImportError):
            supervisor_journal_to_dossier(frame(code=999), device_id=str(uuid.uuid4()))
        with self.assertRaises(SupervisorImportError):
            supervisor_journal_to_dossier(frame(), device_id="not-a-uuid")

    def test_manager_ingests_supervisor_journal_and_creates_backup(self):
        with tempfile.TemporaryDirectory() as temp:
            journal = Path(temp) / "supervisor-events.bin"
            journal.write_bytes(frame())
            manager = DiagnosticsManager(Path(temp) / "manager")
            result = manager.ingest_supervisor_journal(
                journal, device_id=str(uuid.uuid4())
            )
            self.assertEqual(result["validation_state"], "VALIDATED")
            self.assertEqual(result["backup_state"], "BACKUP_VERIFIED")
            token = manager.authorize_local_deletion(result["package_id"])
            self.assertEqual(token["claims"]["package_sha256"], result["package_sha256"])


if __name__ == "__main__":
    unittest.main()
