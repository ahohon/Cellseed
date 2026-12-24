"""Existing CLI must actually execute an authored import-free guest."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from make_prx_empty_fixture import image, START, TEXT_SIZE, PARAM, CODE


class EmptyImportsTests(unittest.TestCase):
    def invoke(self, data, compact):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / 'own.elf'
            f.write_bytes(data)
            r = subprocess.run([BIN, '--lv2-cell-thread' if compact else '--lv2-imports', f],
                               capture_output=True, text=True, timeout=10)
            self.assertEqual(f.read_bytes(), data)
            return r

    def test_guest_executes_all_empty_variants(self):
        for version, compact in ((2, False), (2, True), (4, True)):
            for boundary in (START + PARAM, START + TEXT_SIZE, START + 0x1f0):
                with self.subTest(version=version, compact=compact, boundary=boundary):
                    r = self.invoke(image(version, compact, boundary), compact)
                    expected = [
                        'prx.imports=0 supported=0',
                        'stop=guest-exit pc=0x101ac opcode=0x44000002 retired=12',
                        'prx.calls=0',
                    ]
                    if compact:
                        expected.append('ppu.main_tls_initialized=0')
                    expected += ['lv2.virtual_us=23', 'lv2.exit_status=0']
                    self.assertEqual((r.returncode, r.stderr, r.stdout.splitlines()), (0, '', expected))

    def test_failures_are_before_guest_entry(self):
        for version, compact in ((2, False), (2, True), (4, True)):
            for point in (0, START + PARAM + 4, 0x20000, START + TEXT_SIZE + 4, 0x101f1):
                with self.subTest(version=version, compact=compact, point=point):
                    data = bytearray(image(version, compact))
                    struct.pack_into('>II', data, PARAM + 24, point, point)
                    r = self.invoke(data, compact)
                    self.assertEqual((r.returncode, r.stdout), (1, ''))
                    self.assertIn('imports:', r.stderr)
                    self.assertNotIn('lv2.exit_status', r.stdout)

    def test_guest_failure_is_not_reported_as_success(self):
        for version, compact in ((2, False), (2, True), (4, True)):
            with self.subTest(version=version, compact=compact):
                data = bytearray(image(version, compact))
                # Wrong expected PID: the real conditional branch must take the
                # fixture's failure path, not infer successful empty imports.
                struct.pack_into('>I', data, CODE + 8, 0x2c230002)
                r = self.invoke(data, compact)
                self.assertEqual(r.returncode, 1)
                self.assertIn('stop=guest-exit pc=0x101b8 opcode=0x44000002 retired=7', r.stdout)
                self.assertIn('prx.calls=0', r.stdout)
                self.assertIn('lv2.exit_status=9', r.stdout)


if __name__ == '__main__':
    BIN = str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
