#!/usr/bin/env python3
"""Verify the entry point, guest execution and fail-closed CLI diagnostics."""
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from make_spu_fixture import spu_image


class SpuElfCliTests(unittest.TestCase):
    def execute(self, image, mode="--spu-elf", budget=None):
        with tempfile.TemporaryDirectory() as tmp:
            sample = Path(tmp, "guest.elf")
            sample.write_bytes(image)
            args = [str(BIN), mode, str(sample)]
            if budget is not None:
                args.append(str(budget))
            return subprocess.run(args, text=True, capture_output=True, timeout=10, check=False)

    def test_runs_actual_spu_instructions_from_nonzero_entry(self):
        r = self.execute(spu_image())
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=stop-and-signal pc=0x11c opcode=0x00002123 retired=7 signal=8483",
            "spu.r3=12,13,14,15",
        ])

    def test_budget_accounts_for_loaded_code_only(self):
        r = self.execute(spu_image(), budget=2)
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertIn("stop=budget pc=0x10c opcode=0x00000000 retired=2", r.stdout.splitlines())

    def test_note_header_rejected_with_index_and_without_guest_execution(self):
        malformed = bytearray(spu_image())
        struct.pack_into(">I", malformed, 84, 4)
        r = self.execute(malformed)
        self.assertEqual(r.returncode, 1)
        self.assertIn("unsupported program header or flags (index 1)", r.stderr)
        self.assertEqual(r.stdout, "")

    def test_canonical_rounded_name_note(self):
        image = bytearray(spu_image())
        note, sh = len(image), 0x230
        assert note == 0x210
        image.extend(struct.pack(">III", 8, 8, 1) + b"SPUNAME\0" + b"probe\0\0\0")
        image.extend(bytes(sh - len(image)))
        image.extend(bytes(80))
        struct.pack_into(">I", image, 32, sh)
        struct.pack_into(">H", image, 44, 3)
        struct.pack_into(">HHH", image, 46, 40, 2, 0)
        struct.pack_into(">IIIIIIII", image, 116, 4, note, 0, 0, 28, 0, 4, 16)
        struct.pack_into(">IIIIIIIIII", image, sh + 40, 0, 7, 0, 0, note, 28, 0, 0, 16, 0)
        expected = self.execute(spu_image())
        self.assertEqual(expected.returncode, 0)
        for mode in ("--spu-elf", "--spu-elf-legacy-name"):
            r = self.execute(image, mode)
            self.assertEqual((r.returncode, r.stdout, r.stderr),
                             (expected.returncode, expected.stdout, expected.stderr))
            corrupt = bytearray(image)
            corrupt[note + 27] = 1
            r = self.execute(corrupt, mode)
            self.assertEqual((r.returncode, r.stdout, r.stderr.strip()),
                             (1, "", "spu-elf: unsupported section type or attributes (index 1)"))

    def test_legacy_fixed32_note_opt_in_only(self):
        image = bytearray(spu_image())
        note, sh = len(image), 0x250
        assert note == 0x210
        image.extend(struct.pack(">III", 8, 32, 1) + b"SPUNAME\0" + b"0123456789ABCDEFGHIJKLMNOPQRSTUV")
        image.extend(bytes(sh - len(image)))
        image.extend(bytes(80))
        struct.pack_into(">I", image, 32, sh)
        struct.pack_into(">H", image, 44, 3)
        struct.pack_into(">HHH", image, 46, 40, 2, 0)
        struct.pack_into(">IIIIIIII", image, 116, 4, note, 0, 0, 52, 52, 4, 16)
        struct.pack_into(">IIIIIIIIII", image, sh + 40, 0, 7, 0, 0, note, 52, 0, 0, 16, 0)
        r = self.execute(image)
        self.assertEqual((r.returncode, r.stdout, r.stderr.strip()),
                         (1, "", "spu-elf: unsupported section type or attributes (index 1)"))
        expected = self.execute(spu_image())
        r = self.execute(image, "--spu-elf-legacy-name")
        self.assertEqual((r.returncode, r.stdout, r.stderr),
                         (expected.returncode, expected.stdout, expected.stderr))
        self.assertEqual(r.returncode, 0)
        image[note + 21] = 0xff
        r = self.execute(image, "--spu-elf-legacy-name")
        self.assertEqual((r.returncode, r.stdout, r.stderr.strip()),
                         (1, "", "spu-elf: unsupported section type or attributes (index 1)"))

    def test_elf_cannot_be_executed_as_raw_guest_bytes(self):
        r = self.execute(spu_image(), mode="--spu")
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertIn("stop=unsupported-instruction pc=0x0", r.stdout)


if __name__ == "__main__":
    BIN = Path(sys.argv.pop(1)).resolve()
    unittest.main()

