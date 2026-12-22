#!/usr/bin/env python3
"""Verify genuine public event-flag execution after PPU STWX."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ELF_SHA='f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4'
REF_SHA='5f9051f574a9ad8094f45864cd5eccfd37580b0afdd65172564402d3372d26a2'
STOP='stop=unhandled-import pc=0x1ff00b8 opcode=0x44000002 retired=181981'
PAIR='pair main=175326 worker=6224 creates=6 blocked_joins=1 joins=0 exits=0 live_worker=1 nested=214 nested_live=1 sibling=79 sibling_live=1 third=46 third_live=1 fourth=46 fourth_live=1 fifth=46 fifth_live=1 last_context=2'
SLEEP='sleep caller=0x1000004 seconds=1 deadline_us=2000001 pending=1 completed=1 virtual_us=1000001'

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('emulator',type=Path);p.add_argument('observer',type=Path)
    p.add_argument('elf',type=Path);p.add_argument('reference',type=Path);a=p.parse_args()
    elf=a.elf.read_bytes();ref=a.reference.read_bytes()
    if len(elf)!=93304 or hashlib.sha256(elf).hexdigest()!=ELF_SHA or len(ref)!=2790 or hashlib.sha256(ref).hexdigest()!=REF_SHA:
        raise ValueError('external fixture identity mismatch')
    exe=a.emulator.resolve(strict=True);observer=a.observer.resolve(strict=True)
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/'sys_event_flag.ppu.elf';path.write_bytes(elf)
        def run(cmd,rc):
            r=subprocess.run(cmd,cwd=d,capture_output=True,text=True,timeout=60)
            if r.returncode!=rc or r.stderr or os.listdir(d)!=[path.name] or path.read_bytes()!=elf or a.elf.read_bytes()!=elf or a.reference.read_bytes()!=ref:
                raise ValueError(f'host state or return mismatch: {r.stderr}')
            return r.stdout.splitlines()
        legacy=run([exe,'--lv2-cell-page',path,'5000000'],1)
        if 'stop=unhandled-syscall pc=0x1b1b8 opcode=0x44000002 retired=2713' not in legacy or 'lv2.unhandled_id=82' not in legacy:
            raise ValueError('legacy boundary changed')
        cli=run([exe,'--lv2-cell-page-thread-fifth-sibling-sync',path,'5000000'],1)
        obs=run([observer],0)
        if STOP not in cli or STOP not in obs or PAIR not in obs or SLEEP not in obs:
            raise ValueError('natural stop or observed state differs')
        if 'prx.unhandled=sysPrxForUser:0xaff080a4' not in cli or any(s.startswith('lv2.exit_status=') for s in cli+obs):
            raise ValueError('unexpected import/guest exit')
        if 'flag_waiters=3 enqueued=7 set_woken=3 cancel_woken=0' not in obs:
            raise ValueError('actual event wait transitions differ')
        if not any(s.startswith('lv2.tty.channel=0 bytes=1917 ') for s in cli):
            raise ValueError('CLI prefix size mismatch')
        actual=bytes.fromhex(next(s.split('=',1)[1] for s in obs if s.startswith('tty_hex=')))
        if len(actual)!=1917 or actual!=ref[:len(actual)]:
            raise ValueError('actual public reference prefix mismatch')
        wrong=bytes([ref[0]^1])+ref[1:len(actual)]
        if actual==wrong:raise ValueError('negative oracle mismatch accepted')
        print(STOP);print(PAIR);print(SLEEP);print('prx.unhandled=sysPrxForUser:0xaff080a4')
        print('flag_waiters=3 enqueued=7 set_woken=3 cancel_woken=0')
        print(f'exact {len(actual)}/{len(ref)} TTY prefix SHA256={hashlib.sha256(actual).hexdigest()}, +{len(actual)-1881} bytes, unchanged source, legacy stop intact, negative oracle rejected; no guest exit')
if __name__=='__main__':main()
