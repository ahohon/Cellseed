"""Test both native and MinGW-style program names without host assumptions."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from resolve_test_program import resolve_program


class ResolveProgram(unittest.TestCase):
    def test_explicit_and_implicit_extension(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "observer"
            exe = path.with_suffix(".exe")
            exe.write_bytes(b"synthetic test file")
            self.assertEqual(resolve_program(path), exe.resolve())
            self.assertEqual(resolve_program(exe), exe.resolve())
            path.write_bytes(b"native test file")
            self.assertEqual(resolve_program(path), path.resolve())
            self.assertEqual(resolve_program(exe), exe.resolve())

    def test_missing_and_explicit_extension_fail(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "observer"
            with self.assertRaises(FileNotFoundError):
                resolve_program(path)
            path.with_suffix(".dll.exe").write_bytes(b"unrelated file")
            with self.assertRaises(FileNotFoundError):
                resolve_program(path.with_suffix(".dll"))


if __name__ == "__main__":
    unittest.main()
