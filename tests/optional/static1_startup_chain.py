#!/usr/bin/env python3
"""Connect explicit compact legacy image preflight to existing pinned guest observers.

Usage: python -B tests/optional/static1_startup_chain.py BUILD_DIR STATIC1_ELF
Build with `make all build/static1_guest_trace build/static1_process_params
build/static1_live_fifo_validation` (or corresponding Windows executables).
Only the pinned public plaintext fixture is accepted; no new launch policy.
"""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

PIN = "1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"
EXPECTED = (
    "preflight.profile=cell-legacy-param stage=elf-image status=validated-image-only guest_started=0 retired=0\n"
    "preflight.entry=0x1022c toc=0x380f8 tls_va=0x3049c tls_filesz=0 tls_memsz=132 sparse_image=0\n"
    "preflight.process.version=0x330000 sdk=0x400001 priority=1001 stack=65536 malloc_page=1048576\n"
)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    build, original = [Path(p).resolve(strict=True) for p in sys.argv[1:]]
    payload = original.read_bytes()
    assert hashlib.sha256(payload).hexdigest() == PIN
    suffix = ".exe" if os.name == "nt" else ""
    def exe(name):
        return str((build / (name + suffix)).resolve(strict=True))
    scripts = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory(prefix="cellseed-static1-") as temp:
        copied = Path(temp) / "open static1 image.bin"
        copied.write_bytes(payload)
        def immutable():
            assert copied.read_bytes() == payload and original.read_bytes() == payload
            assert [entry.name for entry in Path(temp).iterdir()] == [copied.name]
        def cli(*args):
            r = subprocess.run([exe("cellseed"), *args], cwd=temp,
                               text=True, capture_output=True, timeout=30)
            immutable()
            return r.returncode, r.stdout, r.stderr
        assert cli("--elf-preflight-cell-legacy-param", str(copied)) == (0, EXPECTED, "")
        assert cli("--elf-preflight-cell", str(copied)) == (
            1, "preflight.profile=cell stage=elf-image status=rejected guest_started=0 retired=0\n",
            "unsupported CELL_LV2 primary process parameters\n")
        assert cli("--lv2-cell-page-ramfs-summary", str(copied), "100000") == (
            1, "", "unsupported CELL_LV2 primary process parameters\n")
        print("Pinned compact legacy preflight: exact metadata, wrong profile and ordinary startup refused; immutable renamed input.", flush=True)
        for script, args in (
            ("static1_guest_trace.py", [exe("static1_guest_trace"), exe("static1_process_params"), str(copied)]),
            ("static1_flip_handler.py", [exe("static1_guest_trace"), str(copied)]),
            ("static1_live_fifo_validation.py", [exe("static1_live_fifo_validation"), str(copied), "--state-prefix"]),
        ):
            subprocess.run([sys.executable, "-B", str(scripts / script), *args], cwd=temp,
                           check=True, timeout=320)
            immutable()
        print("PASS distinct image-only and guest observer profiles; no ordinary startup broadening, renderer or game exit.")


if __name__ == "__main__":
    main()
