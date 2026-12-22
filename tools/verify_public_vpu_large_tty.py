#!/usr/bin/env python3
"""Read-only evidence: compare natural TTY prefix to the pinned public expected bytes."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile
import re
from verify_public_cpu_open import unique

ELF_SIZE=156812
ELF_SHA='06d99e76b1dabcc56c8d72139898055f8584e42dec915072cb387837d47b69b4'
EXPECTED_SIZE=11757642
EXPECTED_SHA='eb028a3d7a9d5b1ac9e4bdd0c96807bda05026d43ac25302dcf253d91cf9bf97'
CAP=16*1024*1024
RAMFS='lv2.ramfs.path=/app_home/output.txt exists=0 open=0 bytes=0 opens=0 writes=0 closes=0'
MODE='--lv2-cell-page-ramfs-tty-large-summary'


def verify(exe,elf,expected,observer,budget):
    exe,observer=exe.resolve(strict=True),observer.resolve(strict=True)
    raw=elf.read_bytes();ref=expected.read_bytes()
    if len(raw)!=ELF_SIZE or hashlib.sha256(raw).hexdigest()!=ELF_SHA:
        raise ValueError('input ELF is not pinned')
    if len(ref)!=EXPECTED_SIZE or hashlib.sha256(ref).hexdigest()!=EXPECTED_SHA:
        raise ValueError('expected data is not pinned')
    if not 1<=budget<=3_000_000_000:raise ValueError('budget must be 1..3000000000')
    with tempfile.TemporaryDirectory() as td:
        cwd=Path(td);path=cwd/'ppu_vpu.ppu.elf';truth=cwd/'ppu_vpu.expected'
        path.write_bytes(raw);truth.write_bytes(ref)
        def run(args):
            r=subprocess.run(args,cwd=td,capture_output=True,text=True,timeout=600)
            if r.returncode not in (0,1) or r.stderr or len(r.stdout)>8192 or set(cwd.iterdir())!={path,truth} or path.read_bytes()!=raw or truth.read_bytes()!=ref:
                raise ValueError('unexpected process/host state: '+r.stderr[:300])
            return r.returncode,r.stdout.splitlines()
        rc,cli=run([exe,MODE,path,str(budget)])
        oc,obs=run([observer,str(budget)])
        if oc!=0:raise ValueError('observer did not verify actual bytes')
        stop=unique(cli,'stop=')
        if stop!=unique(obs,'stop=') or unique(cli,'lv2.ramfs.path=')!=RAMFS or unique(obs,'lv2.ramfs.path=')!=RAMFS:
            raise ValueError('observer and CLI disagree on natural stop or RAMFS')
        match=re.fullmatch(r'tty\.matched_prefix_bytes=(\d+) expected=(\d+) channel=0 capacity=(\d+)',unique(obs,'tty.matched_prefix_bytes='))
        if match is None:raise ValueError('missing prefix evidence')
        count,expected_count,capacity=map(int,match.groups())
        if not 0<=count<=EXPECTED_SIZE or expected_count!=EXPECTED_SIZE or capacity!=CAP:raise ValueError('unexpected count/cap')
        tty_lines=[x for x in cli if x.startswith('lv2.tty.channel=')]
        if count:
            if len(tty_lines)!=1 or not tty_lines[0].startswith(f'lv2.tty.channel=0 bytes={count} '):raise ValueError('TTY metadata disagrees')
            if count>256 and not tty_lines[0].endswith(f' omitted={count-256}'):raise ValueError('bounded preview disagrees')
        elif tty_lines:raise ValueError('unexpected TTY output')
        for prefix in ('lv2.exit_status=','lv2.unhandled_id=','lv2.tty.limit_bytes='):
            if [x for x in cli if x.startswith(prefix)]!=[x for x in obs if x.startswith(prefix)]:raise ValueError('terminal metadata differs: '+prefix)
        exited=stop.startswith('stop=guest-exit ')
        if exited:
            status=int(unique(cli,'lv2.exit_status=').split('=')[1]);expected_rc=0 if status==0 else 1
            if rc!=expected_rc:raise ValueError('native rc disagrees with guest exit')
        elif rc!=1 or any(x.startswith('lv2.exit_status=') for x in cli):raise ValueError('unexpected native/guest exit')
        print(stop)
        print(f'PASS: {count}/{EXPECTED_SIZE} bytes of real TTY match pinned prefix; SHA256={hashlib.sha256(ref[:count]).hexdigest()}; guest_exit={int(exited)}; cap={CAP}')
        if count!=EXPECTED_SIZE or not exited:print('Not a completed guest test.')
        if count<=16384:print('No prefix progress beyond the legacy TTY cap.')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('emulator',type=Path);p.add_argument('elf',type=Path);p.add_argument('expected',type=Path)
    p.add_argument('--observer',type=Path);p.add_argument('--budget',type=int,default=150_000_000);a=p.parse_args()
    try:verify(a.emulator,a.elf,a.expected,a.observer or a.emulator.with_name('inspect_vpu_large_tty'+a.emulator.suffix),a.budget)
    except (OSError,ValueError,subprocess.SubprocessError) as e:p.exit(1,f'public VPU large TTY: {e}\n')
