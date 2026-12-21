import json
import tempfile
import unittest
import uuid
from pathlib import Path
from unittest.mock import patch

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

    def test_rejects_boolean_numbers_malformed_uuid_and_invalid_state_type(self):
        with tempfile.TemporaryDirectory() as temp:
            manager = DiagnosticsManager(Path(temp) / "manager")
            source = Path(temp) / "invalid.json"
            invalid_cases = []
            data = dossier()
            data["created_utc"] = True
            invalid_cases.append(data)
            data = dossier()
            data["events"][0]["severity"] = True
            invalid_cases.append(data)
            data = dossier()
            data["events"][0]["event_id"] = "------------------------------------"
            invalid_cases.append(data)
            data = dossier()
            data["protection_state"] = []
            invalid_cases.append(data)
            for data in invalid_cases:
                source.write_text(json.dumps(data), encoding="utf-8")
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


    def test_project_device_registry_and_priority_queue(self):
        with tempfile.TemporaryDirectory() as temp:
            data = dossier()
            data["events"].append({
                "event_id": str(uuid.uuid4()), "event_code": 7, "severity": 4,
                "timestamp_utc": 1797000001, "operation_code": 0, "result_code": -1,
                "duration_ms": 12, "protection_state": "UNKNOWN"
            })
            source = Path(temp) / "dossier.json"
            source.write_text(json.dumps(data), encoding="utf-8")
            manager = DiagnosticsManager(Path(temp) / "manager")
            project = manager.register_project("cio", "CIO")
            manager.register_device(project["project_id"], data["device_id"])
            self.assertEqual(manager.list_projects()[0]["project_key"], "cio")
            self.assertEqual(manager.list_devices(project["project_id"])[0]["device_id"], data["device_id"])
            second_project = manager.register_project("ged", "GED")
            manager.register_device(second_project["project_id"], data["device_id"])
            self.assertEqual(manager.list_devices(second_project["project_id"])[0]["device_id"], data["device_id"])
            result = manager.ingest(source, project_id=project["project_id"])
            queue = manager.list_occurrences(project_id=project["project_id"])
            self.assertEqual(len(queue), 2)
            self.assertEqual(queue[0]["severity"], 4)
            self.assertEqual(queue[0]["event_label"], "Falha fatal")
            self.assertGreater(queue[0]["priority"], queue[1]["priority"])
            manager.update_occurrence_state(queue[0]["occurrence_id"], "ACKNOWLEDGED")
            updated = manager.list_occurrences(project_id=project["project_id"])
            self.assertEqual(
                next(item for item in updated if item["occurrence_id"] == queue[0]["occurrence_id"])["state"],
                "ACKNOWLEDGED",
            )

    def test_project_ingestion_rejects_unregistered_device(self):
        with tempfile.TemporaryDirectory() as temp:
            data = dossier()
            source = Path(temp) / "dossier.json"
            source.write_text(json.dumps(data), encoding="utf-8")
            manager = DiagnosticsManager(Path(temp) / "manager")
            project = manager.register_project("ged", "GED")
            with self.assertRaises(ManagerError):
                manager.ingest(source, project_id=project["project_id"])
            self.assertFalse((Path(temp) / "manager" / "incoming" / f"{data['package_id']}.json").exists())

    def test_durable_write_removes_partial_file_after_fsync_failure(self):
        with tempfile.TemporaryDirectory() as temp:
            target = Path(temp) / "partial.bin"
            with patch("manager.manager_core.os.fsync", side_effect=OSError("simulated fsync failure")):
                with self.assertRaises(OSError):
                    DiagnosticsManager._write_durable(target, b"partial data")
            self.assertFalse(target.exists())

    def test_duplicate_event_ingestion_cleans_orphaned_files(self):
        with tempfile.TemporaryDirectory() as temp:
            first = dossier("pkg_test_0001")
            source1 = Path(temp) / "first.json"
            source1.write_text(json.dumps(first), encoding="utf-8")
            manager = DiagnosticsManager(Path(temp) / "manager")
            manager.ingest(source1)
            second = dossier("pkg_test_0002")
            second["events"][0]["event_id"] = first["events"][0]["event_id"]
            source2 = Path(temp) / "second.json"
            source2.write_text(json.dumps(second), encoding="utf-8")
            with self.assertRaises(ManagerError):
                manager.ingest(source2)
            self.assertFalse((Path(temp) / "manager" / "incoming" / "pkg_test_0002.json").exists())
            backup_files = list((Path(temp) / "manager" / "backups").glob("*.json"))
            self.assertEqual(len(backup_files), 1)

if __name__ == "__main__":
    unittest.main()
