#!/usr/bin/env python3
"""Exercise the actual CLI with self-generated plaintext ELF fixtures."""
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from make_fixture import elf_image


class Lv2CliTests(unittest.TestCase):
    def run_program(self, program, mode="--lv2", budget=None):
        with tempfile.TemporaryDirectory() as tmp:
            sample = Path(tmp, "sample.elf")
            sample.write_bytes(elf_image(mode.endswith("-v1"), program))
            args = [str(BIN), mode, str(sample)]
            if budget is not None:
                args.append(str(budget))
            return subprocess.run(args, text=True, capture_output=True, timeout=10, check=False)

    def test_cell_lv2_empty_headers_and_real_tls_blocker(self):
        # Original fixture; the optional public probe takes an external ELF.
        original = elf_image(False, "lv2-exit")
        for tls in (False, True):
            with self.subTest(tls=tls), tempfile.TemporaryDirectory() as tmp:
                image = bytearray(original)
                image[7] = 0x66
                tail = bytes(image[256:]); image[256:] = b""
                # Shift the code to a 256-byte-aligned file offset to leave room
                # for extra program headers; guest addresses do not change.
                code_at = 512
                struct.pack_into(">Q",image,64+8,code_at)
                headers = []
                for flags in (4,6,0x06600006):
                    headers.append(struct.pack(">IIQQQQQQ",1,flags,code_at+len(tail),0,0,0,0,65536))
                if tls:
                    headers.append(struct.pack(">IIQQQQQQ",7,4,code_at+len(tail),0x2000,0x2000,0,4,4))
                struct.pack_into(">H",image,56,1+len(headers))
                image[120:]=b"".join(headers)
                sample=Path(tmp,"original.elf"); sample.write_bytes(image.ljust(code_at,b"\0")+tail)
                result=subprocess.run([BIN,"--lv2",sample],text=True,capture_output=True,timeout=10)
                if tls:
                    self.assertEqual((result.returncode,result.stdout,result.stderr),(1,"",
                        "PT_TLS thread-local storage is not supported: phdr=4 filesz=0 memsz=4\n"))
                else:
                    self.assertEqual((result.returncode,result.stdout,result.stderr),(0,
                        "stop=guest-exit pc=0x1010 opcode=0x44000002 retired=5\nlv2.exit_status=0\n",""))

    def test_virtual_clock_read_from_elf(self):
        for mode in ("--lv2", "--lv2-v1"):
            with self.subTest(mode=mode):
                r = self.run_program("lv2-clock", mode)
                self.assertEqual(r.returncode, 0, (r.stdout, r.stderr))
                self.assertEqual(r.stdout.splitlines(), [
                    "stop=guest-exit pc=0x1050 opcode=0x44000002 retired=20",
                    "lv2.virtual_us=1000023",
                    "lv2.exit_status=0",
                ])

    def test_wait_boundary_does_not_restore_the_budget(self):
        r = self.run_program("lv2-clock", budget=3)
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=timer-wait pc=0x1008 opcode=0x44000002 retired=3",
            "lv2.wait_until_us=1000000",
        ])
        r = self.run_program("lv2-clock", budget=4)
        self.assertEqual(r.returncode, 1)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=budget pc=0x1010 opcode=0x00000000 retired=4",
            "lv2.virtual_us=1000000",
        ])

    def test_heap_guest_roundtrip(self):
        for mode in ("--lv2", "--lv2-v1"):
            with self.subTest(mode=mode):
                r = self.run_program("lv2-heap", mode)
                self.assertEqual(r.returncode, 0, (r.stdout, r.stderr))
                self.assertIn("lv2.exit_status=0", r.stdout.splitlines())

    def test_heap_guest_faults_on_stale_load(self):
        r = self.run_program("lv2-heap-stale")
        self.assertEqual(r.returncode, 1, (r.stdout, r.stderr))
        self.assertIn("stop=memory-fault", r.stdout)
        self.assertIn("opcode=0x81060000", r.stdout)
        self.assertNotIn("exit_status=", r.stdout)

    def test_heap_cannot_write_into_rx_segment(self):
        r = self.run_program("lv2-heap-readonly")
        self.assertEqual(r.returncode, 0, (r.stdout, r.stderr))
        self.assertIn("lv2.exit_status=0", r.stdout.splitlines())

    def test_return_then_exit(self):
        for mode in ("--lv2", "--lv2-v1"):
            with self.subTest(mode=mode):
                r = self.run_program("lv2-exit", mode)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(r.stdout.splitlines(), [
                    "stop=guest-exit pc=0x1010 opcode=0x44000002 retired=5",
                    "lv2.exit_status=0",
                ])

    def test_raw_mode_remains_opt_in(self):
        r = self.run_program("lv2-exit", "--elf")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=syscall pc=0x1004 opcode=0x44000002 retired=2",
            "ppu.r3=0",
        ])

    def test_unhandled_call_is_diagnostic_and_fails(self):
        r = self.run_program("lv2-unknown")
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=unhandled-syscall pc=0x1004 opcode=0x44000002 retired=2",
            "lv2.unhandled_id=1234",
        ])

    def test_guest_nonzero_status_is_signed_and_explicit(self):
        r = self.run_program("lv2-nonzero")
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertIn("lv2.exit_status=-2", r.stdout.splitlines())

    def test_budget_is_not_reset_after_getpid(self):
        r = self.run_program("lv2-exit", budget=2)
        self.assertEqual(r.returncode, 1, r.stderr)
        self.assertEqual(r.stdout.splitlines(), [
            "stop=budget pc=0x1008 opcode=0x00000000 retired=2",
        ])


if __name__ == "__main__":
    BIN = Path(sys.argv.pop(1)).resolve()
    unittest.main()

