#!/usr/bin/env python3
"""Prove only the naturally emitted TTY prefix of one pinned public VMX ELF."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

from verify_public_cpu_open import unique

ELF_SIZE = 156812
ELF_SHA = '06d99e76b1dabcc56c8d72139898055f8584e42dec915072cb387837d47b69b4'
PREFIX_SIZE = 16384
PREFIX_SHA = '178b9390891912ebec978ce3e493092f8dee666936423a78c9487e1e0880302c'
EXPECTED_SIZE = 11757642
STOP = 'stop=model-limit pc=0x1cfc8 opcode=0x44000002 retired=3241111'
RAMFS = 'lv2.ramfs.path=/app_home/output.txt exists=0 open=0 bytes=0 opens=0 writes=0 closes=0'


def verify(exe, elf, observer):
    exe, observer = exe.resolve(strict=True), observer.resolve(strict=True)
    raw = elf.read_bytes()
    if len(raw) != ELF_SIZE or hashlib.sha256(raw).hexdigest() != ELF_SHA:
        raise ValueError('input ELF is not pinned')
    with tempfile.TemporaryDirectory() as td:
        path = Path(td)/'ppu_vpu.ppu.elf'
        path.write_bytes(raw)

        def run(args, exit_code):
            r = subprocess.run(args,cwd=td,capture_output=True,text=True,timeout=60)
            if r.returncode != exit_code or r.stderr or list(Path(td).iterdir()) != [path] or path.read_bytes() != raw:
                raise ValueError('unexpected process/host state')
            return r.stdout.splitlines()

        cli = run([exe,'--lv2-cell-page-ramfs-summary',path,'50000000'],1)
        if unique(cli,'stop=') != STOP or unique(cli,'lv2.ramfs.path=') != RAMFS:
            raise ValueError('unexpected natural stop')
        tty = unique(cli,'lv2.tty.channel=')
        if not tty.startswith('lv2.tty.channel=0 bytes=16384 ') or not tty.endswith(' omitted=16128'):
            raise ValueError('unexpected TTY metadata')
        if unique(cli,'lv2.tty.limit_bytes=') != 'lv2.tty.limit_bytes=16384':
            raise ValueError('TTY model limit changed')
        boundary = run([exe,'--lv2-cell-page-ramfs-summary',path,'3241110'],1)
        if boundary != [s if s != STOP else 'stop=budget pc=0x1cfc8 opcode=0x00000000 retired=3241110'
                        for s in cli if s != 'lv2.tty.limit_bytes=16384']:
            raise ValueError('state before rejected TTY write differs')
        if any(s.startswith(('lv2.exit_status=', 'lv2.unhandled_id=')) for s in cli):
            raise ValueError('unexpected guest exit or syscall')
        observed = run([observer,path.name],0)
        if unique(observed,'stop=') != STOP or unique(observed,'lv2.ramfs.path=') != RAMFS:
            raise ValueError('observer disagrees with CLI')
        data = bytes.fromhex(unique(observed,'tty_hex=').split('=',1)[1])
        if len(data) != PREFIX_SIZE or hashlib.sha256(data).hexdigest() != PREFIX_SHA:
            raise ValueError('TTY prefix differs from fixed public expected prefix')
        print(f'PASS: {PREFIX_SIZE}/{EXPECTED_SIZE} bytes of real TTY match prefix SHA-256; no guest exit; TTY model limit reached')


if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator',type=Path)
    p.add_argument('elf',type=Path)
    p.add_argument('--observer',type=Path)
    a=p.parse_args()
    try:
        verify(a.emulator,a.elf,a.observer or a.emulator.with_name('inspect_cpu_output'+a.emulator.suffix))
    except (OSError,ValueError,subprocess.SubprocessError) as e:
        p.exit(1,f'public VPU prefix: {e}\n')
