#!/usr/bin/env python3
"""Pinned open sys_process PPU launch checkpoint; no invented parent PID."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

PIN = '94525e8afad06ef75d55935c339d108e9b85e1a0816e687b849434d2ae164133'
SIZE = 97692
PREFLIGHT = (
    'preflight.profile=cell stage=elf-image status=validated-image-only guest_started=0 retired=0',
    'preflight.entry=0x1022c toc=0x28080 tls_va=0x202e4 tls_filesz=0 tls_memsz=132 sparse_image=0',
)
LAUNCH = (
    'prx.imports=15 supported=10',
    'stop=unhandled-syscall pc=0x1abc4 opcode=0x44000002 retired=7869',
    r'lv2.tty.channel=0 bytes=25 text="sys_process_getpid:\n0x1\n\n"',
    'lv2.ramfs.path=/app_home/output.txt exists=0 open=0 bytes=0 opens=0 writes=0 closes=0',
    'prx.calls=25',
    'prx.atexitspawn.descriptor=0x20070',
    'prx.at_Exitspawn.descriptor=0x20068',
    'ppu.main_tls_initialized=1',
    'lv2.unhandled_id=18',
)


def require(condition, description):
    if not condition:
        raise ValueError(description)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator', type=Path)
    p.add_argument('fixture', type=Path)
    args = p.parse_args()
    exe = args.emulator.resolve(strict=True)
    original = args.fixture.resolve(strict=True)
    require(original.is_file() and original.stat().st_size == SIZE,
            'expected pinned public plaintext fixture size')
    data = original.read_bytes()
    require(hashlib.sha256(data).hexdigest() == PIN and data[:4] == b'\x7fELF',
            'expected pinned public plaintext fixture digest/signature')
    with tempfile.TemporaryDirectory(prefix='cellseed-sys-process-') as name:
        d = Path(name)
        owned = d/'sys_process.ppu.elf'
        owned.write_bytes(data)
        for mode, extra, rc, lines in (
                ('--elf-preflight-cell', [], 0, PREFLIGHT),
                ('--lv2-cell-page-ramfs-summary', ['1000000'], 1, LAUNCH)):
            r = subprocess.run([exe, mode, owned, *extra], cwd=d, capture_output=True,
                               text=True, timeout=30)
            observed = tuple(r.stdout.splitlines())
            require((r.returncode, observed, r.stderr) == (rc, lines, ''),
                    f'{mode} boundary changed: rc={r.returncode}, stdout={r.stdout!r}, stderr={r.stderr!r}')
            require(owned.read_bytes() == data and {f.name for f in d.iterdir()} == {owned.name},
                    'guest input changed or unexpected host file appeared')
            print(*observed, sep='\n')
    require(original.read_bytes() == data, 'external input changed')
    print('PASS: image-only validation and actual 7869 retired / 25 imports; virtual PID 1; raw 18 parent query unhandled, no guest exit or physical/game claim')


if __name__ == '__main__':
    main()
