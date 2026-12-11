import importlib.util
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).parents[2] / "experiments" / "journal" / "benchmark.py"
SPEC = importlib.util.spec_from_file_location("journal_benchmark", SCRIPT)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class JournalFormatTests(unittest.TestCase):
    def test_binary_round_trip(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "events.bin"
            with path.open("wb") as stream:
                for sequence in range(1, 6):
                    stream.write(MODULE.encode_frame(MODULE.event(sequence)))
            self.assertEqual(MODULE.recover_binary(path), (5, False))

    def test_binary_truncated_tail_is_detected(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "events.bin"
            with path.open("wb") as stream:
                for sequence in range(1, 4):
                    stream.write(MODULE.encode_frame(MODULE.event(sequence)))
            with path.open("r+b") as stream:
                stream.truncate(path.stat().st_size - 7)
            self.assertEqual(MODULE.recover_binary(path), (2, True))

    def test_binary_checksum_corruption_is_detected(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "events.bin"
            path.write_bytes(MODULE.encode_frame(MODULE.event(1)))
            raw = bytearray(path.read_bytes())
            raw[20] ^= 0x01
            path.write_bytes(raw)
            self.assertEqual(MODULE.recover_binary(path), (0, True))

    def test_jsonl_round_trip(self):
        import json
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "events.jsonl"
            path.write_text(
                "".join(json.dumps(MODULE.event(i)) + "\n" for i in range(1, 4)),
                encoding="utf-8",
            )
            self.assertEqual(MODULE.recover_jsonl(path), (3, False))


if __name__ == "__main__":
    unittest.main()
