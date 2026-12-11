import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

from manager.cli import main


class ManagerCliTests(unittest.TestCase):
    def test_init_project_registration_and_listing(self):
        with tempfile.TemporaryDirectory() as temp:
            root = str(Path(temp) / "manager")
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                self.assertEqual(main(["--root", root, "init"]), 0)
            self.assertEqual(json.loads(output.getvalue())["status"], "initialized")

            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                self.assertEqual(main(["--root", root, "project", "add", "cio", "CIO"]), 0)
            project = json.loads(output.getvalue())
            self.assertEqual(project["project_key"], "cio")

            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                self.assertEqual(main(["--root", root, "project", "list"]), 0)
            self.assertEqual(json.loads(output.getvalue())[0]["project_id"], project["project_id"])

    def test_cli_rejects_invalid_queue_limit(self):
        with tempfile.TemporaryDirectory() as temp:
            errors = io.StringIO()
            with contextlib.redirect_stderr(errors):
                self.assertEqual(main(["--root", temp, "queue", "--limit", "0"]), 2)
            self.assertIn("occurrence limit", errors.getvalue())


if __name__ == "__main__":
    unittest.main()
