#!/usr/bin/env python3
"""Bounded CLI format dispatch on inert, locally authored input only."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from make_spu_fixture import spu_image

SCE = "SCE/SELF-family signature detected; container unvalidated and unsupported; guest not started\n"
UNKNOWN = "unrecognized executable signature; expected a plaintext ELF file; guest not started\n"
SHORT = "truncated executable format signature; guest not started\n"
INCOMPLETE = "incomplete or unsupported ELF64 header; guest not started\n"
SPU_NOT_ELF = "spu-elf: expected plaintext ELF32 magic and complete header\n"
CAP = "input size outside allowed range\n"
PIN = "not a pinned plaintext sparse startup fixture\n"
PPU_MODES = ("--elf", "--elf-v1", "--lv2", "--lv2-cell-page-ramfs-summary", "--gcm-user-fifo")
SPU_MODES = ("--spu-elf", "--spu-elf-legacy-name")
PREFLIGHT = ("--elf-preflight-cell", "--elf-preflight-cell-sparse")
PIN_MODE = "--lv2-cell-sparse-startup-082"

class SignatureGate(unittest.TestCase):
    def run_file(self, mode, path):
        r = subprocess.run([BIN, mode, str(path)], capture_output=True, text=True, timeout=10, check=False)
        return r.returncode, r.stdout, r.stderr

    def reject(self, mode, path, error):
        expected = ""
        if mode in PREFLIGHT:
            profile = "cell-sparse" if mode.endswith("sparse") else "cell"
            expected = f"preflight.profile={profile} stage=elf-image status=rejected guest_started=0 retired=0\n"
        elif mode == PIN_MODE:
            expected = "startup.profile=cell-sparse-082 status=rejected guest_started=0 retired=0\n"
        self.assertEqual(self.run_file(mode, path), (1, expected, error))

    def test_inert_exact_cap_and_oversize_opaque_inputs(self):
        # Sparse file holes are inert and for tests only; no protected payload.
        routes = ((PPU_MODES + PREFLIGHT + (PIN_MODE,), 64 << 20), (SPU_MODES, 4 << 20), (("--spu",), 256 << 10))
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, "synthetic misleading.elf")
            for modes, limit in routes:
                for signature in (b"SCE\0", b"NOPE"):
                    if signature != b"SCE\0" and "--spu" in modes:
                        continue # raw words have no required magic
                    initial = signature + b"inert synthetic test filler"
                    path.write_bytes(initial)
                    with path.open("r+b") as f:
                        f.truncate(limit)
                        f.seek(limit - 4)
                        f.write(b"TAIL")
                    for mode in modes:
                        with self.subTest(mode=mode, signature=signature, limit=limit):
                            error = PIN if mode == PIN_MODE else SCE if signature == b"SCE\0" else SPU_NOT_ELF if mode in SPU_MODES else UNKNOWN
                            self.reject(mode, path, error)
                    self.assertEqual(path.stat().st_size, limit)
                    with path.open("rb") as f:
                        self.assertEqual(f.read(len(initial)), initial)
                        f.seek(limit - 4)
                        self.assertEqual(f.read(4), b"TAIL")
                    with path.open("r+b") as f:
                        f.truncate(limit + 1)
                    for mode in modes:
                        self.reject(mode, path, CAP)

    def test_short_and_bad_magic_errors(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, "owned.bin")
            for payload, expected in ((b"", CAP), (b"S", SHORT), (b"\x7fEL", SHORT), (b"\x7fELF", INCOMPLETE), (b"\x7fELF" + bytes(59), INCOMPLETE), (b"SCE\0", SCE), (b"SCE!", UNKNOWN)):
                path.write_bytes(payload)
                for mode in PPU_MODES + PREFLIGHT:
                    self.reject(mode, path, expected)
                self.reject(PIN_MODE, path, CAP if not payload else PIN)
                for mode in SPU_MODES:
                    if len(payload) == 63 and payload.startswith(b"\x7fELF"):
                        continue # complete SPU header, existing loader owns later validation
                    self.reject(mode, path, CAP if not payload else SCE if payload == b"SCE\0" else SPU_NOT_ELF)

    def test_nonregular_inputs_and_plaintext_raw_compatibility(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            paths = [directory, directory / "missing"]
            if hasattr(os, "mkfifo"):
                fifo = directory / "inert-fifo"
                os.mkfifo(fifo)
                paths.append(fifo)
            for path in paths:
                for mode in PPU_MODES + PREFLIGHT + (PIN_MODE,) + SPU_MODES + ("--spu",):
                    self.reject(mode, path, "cannot open input\n")
            valid = directory / "owned-plaintext.bin"
            valid.write_bytes(spu_image())
            for mode in SPU_MODES:
                self.assertEqual(self.run_file(mode, valid), (0,
                    "stop=stop-and-signal pc=0x11c opcode=0x00002123 retired=7 signal=8483\nspu.r3=12,13,14,15\n", ""))
            raw = directory / "owned-raw.bin"
            raw.write_bytes(bytes.fromhex("00002123"))
            self.assertEqual(self.run_file("--spu", raw), (0,
                "stop=stop-and-signal pc=0x0 opcode=0x00002123 retired=1 signal=8483\n", ""))

if __name__ == "__main__":
    BIN = str(Path(sys.argv.pop(1)).resolve())
    unittest.main()
