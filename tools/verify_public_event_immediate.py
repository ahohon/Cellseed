#!/usr/bin/env python3
"""Verify only natural public event-flag prefix and explicit wait barrier."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile
from verify_public_cpu_open import unique
ELF_SIZE=93304
ELF_SHA='f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4'
EXPECTED_SIZE=2790
EXPECTED_SHA='5f9051f574a9ad8094f45864cd5eccfd37580b0afdd65172564402d3372d26a2'
LEGACY='stop=unhandled-syscall pc=0x1b1b8 opcode=0x44000002 retired=2713'
OPT_IN='stop=model-limit pc=0x1b298 opcode=0x44000002 retired=25053'

def verify(exe,elf,expected,observer):
    exe,observer=exe.resolve(strict=True),observer.resolve(strict=True)
    raw=elf.read_bytes();ref=expected.read_bytes()
    if len(raw)!=ELF_SIZE or hashlib.sha256(raw).hexdigest()!=ELF_SHA:raise ValueError('input ELF is not pinned')
    if len(ref)!=EXPECTED_SIZE or hashlib.sha256(ref).hexdigest()!=EXPECTED_SHA:raise ValueError('expected data is not pinned')
    with tempfile.TemporaryDirectory() as d:
        cwd=Path(d);path=cwd/'sys_event_flag.ppu.elf';path.write_bytes(raw)
        def run(args,code):
            r=subprocess.run(args,cwd=d,capture_output=True,text=True,timeout=30)
            if r.returncode!=code or r.stderr or len(r.stdout)>8192 or list(cwd.iterdir())!=[path] or path.read_bytes()!=raw:raise ValueError('unexpected process/host state: '+r.stderr[:300])
            return r.stdout.splitlines()
        legacy=run([exe,'--lv2-cell-page',path,'5000000'],1)
        cli=run([exe,'--lv2-cell-page-event-flags-immediate',path,'5000000'],1)
        obs=run([observer],0)
        if unique(legacy,'stop=')!=LEGACY or unique(legacy,'lv2.unhandled_id=')!='lv2.unhandled_id=82':raise ValueError('legacy stop differs')
        if any(s.startswith(('lv2.event_flags','lv2.tty.channel=','lv2.exit_status=')) for s in legacy):raise ValueError('legacy path changed')
        if unique(cli,'stop=')!=OPT_IN or unique(obs,'stop=')!=OPT_IN or unique(obs,'event.blocked_syscall=')!='event.blocked_syscall=85' or any(s.startswith('lv2.unhandled_id=') for s in cli):raise ValueError('natural stop differs')
        if any(s.startswith('lv2.exit_status=') for s in cli+obs):raise ValueError('unexpected guest exit')
        if unique(cli,'lv2.event_flags ')!='lv2.event_flags creates=1 destroys=0 gets=0 sets=0 clears=0 reaped=0 live=1':raise ValueError('event flag state differs')
        if unique(cli,'lv2.event_immediate ')!='lv2.event_immediate waits=0 trywaits=0 busy=0' or unique(obs,'event.wait rollback ')!='event.wait rollback mask=1 mode=1 timeout_us=1 pattern=0 result_unchanged=1 registers_unchanged=1':raise ValueError('rollback differs')
        if sum(s.startswith('event.create after=') for s in obs)!=4:raise ValueError('create observations differ')
        tty=bytes.fromhex(unique(obs,'tty_hex=').split('=',1)[1])
        if len(tty)!=260 or tty!=ref[:len(tty)]:raise ValueError('actual TTY prefix differs')
        if not unique(cli,'lv2.tty.channel=').startswith('lv2.tty.channel=0 bytes=260 '):raise ValueError('TTY metadata differs')
        for s in obs:
            if s.startswith(('event.create ','event.wait ')):print(s)
        print(LEGACY+' lv2.unhandled_id=82')
        print(OPT_IN+' event.blocked_syscall=85')
        print(f'PASS: {len(tty)}/{EXPECTED_SIZE} bytes match pinned TTY prefix SHA256={hashlib.sha256(tty).hexdigest()}; 4 verified create calls, timed wait stopped transactionally; no guest exit')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('emulator',type=Path);p.add_argument('elf',type=Path);p.add_argument('expected',type=Path);p.add_argument('--observer',type=Path);a=p.parse_args()
    try:verify(a.emulator,a.elf,a.expected,a.observer or a.emulator.with_name('inspect_public_event_immediate'+a.emulator.suffix))
    except (OSError,ValueError,subprocess.SubprocessError) as e:p.exit(1,f'public event flags: {e}\n')
