#!/usr/bin/env python3
"""Verify only natural public event-flag prefix and explicit wait barrier."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
from verify_public_cpu_open import unique
ELF_SIZE=93304
ELF_SHA='f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4'
EXPECTED_SIZE=2790
EXPECTED_SHA='5f9051f574a9ad8094f45864cd5eccfd37580b0afdd65172564402d3372d26a2'
LEGACY='stop=unhandled-syscall pc=0x1b1b8 opcode=0x44000002 retired=2713'
OPT_IN='stop=unhandled-import pc=0x1ff0028 opcode=0x44000002 retired=175295'

def verify(exe,elf,expected,observer):
    exe,observer=exe.resolve(strict=True),observer.resolve(strict=True)
    raw=elf.read_bytes();ref=expected.read_bytes()
    if len(raw)!=ELF_SIZE or hashlib.sha256(raw).hexdigest()!=ELF_SHA:raise ValueError('input ELF is not pinned')
    if len(ref)!=EXPECTED_SIZE or hashlib.sha256(ref).hexdigest()!=EXPECTED_SHA:raise ValueError('expected data is not pinned')
    with tempfile.TemporaryDirectory() as d:
        cwd=Path(d);path=cwd/'sys_event_flag.ppu.elf';path.write_bytes(raw)
        def run(args,code):
            r=subprocess.run(args,cwd=d,capture_output=True,text=True,timeout=30)
            if r.returncode!=code or r.stderr or len(r.stdout)>8192 or os.listdir(cwd)!=[path.name] or path.read_bytes()!=raw:raise ValueError('unexpected process/host state: '+r.stderr[:300])
            return r.stdout.splitlines()
        legacy=run([exe,'--lv2-cell-page',path,'5000000'],1)
        cli=run([exe,'--lv2-cell-page-event-flags-cancel',path,'5000000'],1)
        obs=run([observer],0)
        if unique(legacy,'stop=')!=LEGACY or unique(legacy,'lv2.unhandled_id=')!='lv2.unhandled_id=82':raise ValueError('legacy stop differs')
        if any(s.startswith(('lv2.event_flags','lv2.tty.channel=','lv2.exit_status=')) for s in legacy):raise ValueError('legacy path changed')
        if unique(cli,'stop=')!=OPT_IN or unique(obs,'stop=')!=OPT_IN or unique(obs,'prx.unhandled=')!='prx.unhandled=sysPrxForUser:0x24a1ea07' or unique(cli,'prx.unhandled=')!='prx.unhandled=sysPrxForUser:0x24a1ea07':raise ValueError('natural stop differs')
        if any(s.startswith('lv2.exit_status=') for s in cli+obs):raise ValueError('unexpected guest exit')
        if unique(cli,'lv2.event_flags ')!='lv2.event_flags creates=3 destroys=1 gets=0 sets=0 clears=0 reaped=0 live=2':raise ValueError('event flag state differs')
        if unique(cli,'lv2.event_timed ')!='lv2.event_timed waits=1 timeouts=1' or unique(cli,'lv2.virtual_us=')!='lv2.virtual_us=1' or unique(obs,'event.wait ')!='event.wait registered=25053 early_poll_retired=0 deadline_us=1 completed_us=1 rc=0x8001000b result=0 pattern=0 registers_preserved=1':raise ValueError('deadline differs')
        if unique(obs,'thread.create trap ')!='thread.create trap out=0xd0100d60 desc=0x20098 entry=0x11630 toc=0x280a8 arg=0x0 tls=0x1fd8000 priority=1500 stack=4096 flags=1':raise ValueError('thread create ABI differs')
        if sum(s.startswith('event.create after=') for s in obs)!=6 or sum(s.startswith('event.cancel after=') for s in obs)!=2 or unique(cli,'lv2.event_cancel ')!='lv2.event_cancel calls=0 woken=0':raise ValueError('create/cancel observations differ')
        tty=bytes.fromhex(unique(obs,'tty_hex=').split('=',1)[1])
        if len(tty)!=1863 or tty!=ref[:len(tty)]:raise ValueError('actual TTY prefix differs')
        if not unique(cli,'lv2.tty.channel=').startswith('lv2.tty.channel=0 bytes=1863 '):raise ValueError('TTY metadata differs')
        for s in obs:
            if s.startswith(('event.create ','event.wait ','event.cancel ','thread.create ')):print(s)
        print(LEGACY+' lv2.unhandled_id=82')
        print(OPT_IN+' prx.unhandled=sysPrxForUser:0x24a1ea07')
        print(f'PASS: {len(tty)}/{EXPECTED_SIZE} bytes match pinned TTY prefix SHA256={hashlib.sha256(tty).hexdigest()}; two real invalid cancel calls; stopped at worker creation; no guest exit')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('emulator',type=Path);p.add_argument('elf',type=Path);p.add_argument('expected',type=Path);p.add_argument('--observer',type=Path);a=p.parse_args()
    try:verify(a.emulator,a.elf,a.expected,a.observer or a.emulator.with_name('inspect_public_thread_create'+a.emulator.suffix))
    except (OSError,ValueError,subprocess.SubprocessError) as e:p.exit(1,f'public event flags: {e}\n')
