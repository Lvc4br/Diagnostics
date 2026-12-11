import json
import tempfile
import unittest
import uuid
from pathlib import Path

from manager.manager_core import DiagnosticsManager, ManagerError


def dossier(package_id="pkg_test_0001"):
    return {
        "schema_version": 1, "package_id": package_id,
        "device_id": str(uuid.uuid4()), "created_utc": 1797000000,
        "protection_state": "NORMAL",
        "events": [{
            "event_id": str(uuid.uuid4()), "event_code": 1, "severity": 1,
            "timestamp_utc": 1797000000, "operation_code": 0, "result_code": 0,
            "duration_ms": 0, "protection_state": "NORMAL"
        }]
    }


class ManagerCoreTests(unittest.TestCase):
    def test_ingest_backup_and_authorize_exact_package(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "dossier.json"
            source.write_text(json.dumps(dossier()), encoding="utf-8")
            manager = DiagnosticsManager(Path(temp) / "manager")
            result = manager.ingest(source)
            token = manager.authorize_local_deletion(result["package_id"])
            self.assertTrue(manager.verify_deletion_authorization(token, source))
            source.write_text(source.read_text(encoding="utf-8") + " ", encoding="utf-8")
            self.assertFalse(manager.verify_deletion_authorization(token, source))

    def test_rejects_free_text_or_unknown_fields(self):
        with tempfile.TemporaryDirectory() as temp:
            data = dossier()
            data["events"][0]["message"] = "sensitive free text"
            source = Path(temp) / "bad.json"
            source.write_text(json.dumps(data), encoding="utf-8")
            manager = DiagnosticsManager(Path(temp) / "manager")
            with self.assertRaises(ManagerError):
                manager.ingest(source)

    def test_rejects_duplicate_package(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "dossier.json"
            source.write_text(json.dumps(dossier()), encoding="utf-8")
            manager = DiagnosticsManager(Path(temp) / "manager")
            manager.ingest(source)
            with self.assertRaises(ManagerError):
                manager.ingest(source)

    def test_rejects_unknown_event_code(self):
        with tempfile.TemporaryDirectory() as temp:
            data = dossier()
            data["events"][0]["event_code"] = 999
            source = Path(temp) / "bad.json"
            source.write_text(json.dumps(data), encoding="utf-8")
            manager = DiagnosticsManager(Path(temp) / "manager")
            with self.assertRaises(ManagerError):
                manager.ingest(source)


if __name__ == "__main__":
    unittest.main()
