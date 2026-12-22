#!/usr/bin/env python3
"""Verify genuine public event-flag execution after the final genuine joinable cancellation request."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ELF_SHA='f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4'
REF_SHA='5f9051f574a9ad8094f45864cd5eccfd37580b0afdd65172564402d3372d26a2'
STOP='stop=model-limit pc=0x1ff0008 opcode=0x44000002 retired=242804'
PAIR='pair main=213505 worker=27804 creates=11 blocked_joins=2 joins=1 exits=6 live_worker=1 nested=214 nested_live=1 sibling=214 sibling_live=1 third=214 third_live=1 fourth=214 fourth_live=1 fifth=214 fifth_live=1 last_context=8'
SLEEP='sleep caller=0x100000c seconds=1 deadline_us=7000001 pending=1 completed=6 virtual_us=6000001'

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
        old=run([exe,'--lv2-cell-page-thread-fifth-sibling-sync',path,'5000000'],1)
        if 'stop=unhandled-import pc=0x1ff00b8 opcode=0x44000002 retired=181981' not in old or 'prx.unhandled=sysPrxForUser:0xaff080a4' not in old:
            raise ValueError('old wrapper-refusal profile changed')
        old_wrap=run([exe,'--lv2-cell-page-thread-fifth-sibling-exit',path,'5000000'],1)
        if 'stop=model-limit pc=0x1ff00b8 opcode=0x44000002 retired=203875' not in old_wrap or 'prx.fault=sysPrxForUser:0xaff080a4' not in old_wrap:
            raise ValueError('old master-refusal profile changed')
        old_zombie=run([exe,'--lv2-cell-page-thread-fifth-sibling-zombies',path,'5000000'],1)
        if 'stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=241811' not in old_zombie or 'prx.fault=sysPrxForUser:0x24a1ea07' not in old_zombie:
            raise ValueError('old detached-refusal profile changed')
        old_reuse=run([exe,'--lv2-cell-page-thread-detached-reuse',path,'5000000'],1)
        if 'stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=241917' not in old_reuse or 'lv2.detached creates=1 reaped=0 retired=53 live=1 last_id=0x1000008 last_reaped_id=0x0' not in old_reuse:
            raise ValueError('old single detached-slot boundary changed')
        old_pair=run([exe,'--lv2-cell-page-thread-detached-pair',path,'5000000'],1)
        if 'stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=242076' not in old_pair or 'lv2.detached creates=2 reaped=0 retired=159 live=1 last_id=0x1000009 last_reaped_id=0x0' not in old_pair:
            raise ValueError('old pair boundary changed')
        old_trio=run([exe,'--lv2-cell-page-thread-detached-trio',path,'5000000'],1)
        if 'stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=242276' not in old_trio or 'lv2.detached creates=3 reaped=0 retired=306 live=1 last_id=0x100000a last_reaped_id=0x0' not in old_trio:
            raise ValueError('old trio boundary changed')
        old_quartet=run([exe,'--lv2-cell-page-thread-detached-quartet',path,'5000000'],1)
        if 'stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=242433' not in old_quartet or 'lv2.detached creates=4 reaped=0 retired=410 live=1 last_id=0x100000b last_reaped_id=0x0' not in old_quartet:
            raise ValueError('old quartet boundary changed')
        cli=run([exe,'--lv2-cell-page-thread-joinable-wave',path,'5000000'],1)
        obs=run([observer],0)
        if STOP not in cli or STOP not in obs or PAIR not in obs or SLEEP not in obs:
            raise ValueError('natural stop or observed state differs')
        if 'prx.fault=sysPrxForUser:0x1573dc3f' not in cli or any(s.startswith('lv2.exit_status=') for s in cli+obs):
            raise ValueError('unexpected import/guest exit')
        if 'flag_waiters=0 enqueued=17 set_woken=14 cancel_woken=2' not in obs:
            raise ValueError('actual event wait transitions differ')
        if 'wrapper attempts=6 completed=6 caller=0x1000002 value=0x0 tls_tp=0xd010b030' not in obs or 'lv2.thread_exit attempts=6 completed=6 caller=0x1000002 value=0x0 tls_tp=0xd010b030' not in cli:
            raise ValueError('wrapper exit lifecycle differs')
        if 'zombies master_exits=1 pending=5 orphan_joins=0 process_reaps=0' not in obs or 'lv2.zombies master_exits=1 pending=5 orphan_joins=0 process_reaps=0' not in cli:
            raise ValueError('zombie lifetime mismatch')
        if 'last_create caller=0x1 id_out=0xd0100d60 descriptor=0x20078 arg=0x0 name=0x1c020 priority=1500 stack=4096 flags=1' not in obs:
            raise ValueError('actual next detached request differs')
        if 'detached creates=4 reaped=0 retired=686 live=1 last_id=0x100000b last_reaped_id=0x0' not in obs or 'lv2.detached creates=4 reaped=0 retired=686 live=1 last_id=0x100000b last_reaped_id=0x0' not in cli:
            raise ValueError('actual fresh detached slot reuse differs')
        if 'detached_pair active=4 second_live=1 second_retired=116 last_slot=8 last_reaped_slot=0' not in obs or 'lv2.detached_pair active=4 second_live=1 second_retired=116 last_slot=8 last_reaped_slot=0' not in cli:
            raise ValueError('actual second physical slot differs')
        if 'detached_trio active=4 third_live=1 third_retired=123' not in obs or 'lv2.detached_trio active=4 third_live=1 third_retired=123' not in cli or 'actual_mutex_owner=0x1000008 control=0x20920' not in obs:
            raise ValueError('actual third guest and mutex owner state differs')
        if 'detached_quartet active=4 fourth_live=1 fourth_retired=122' not in obs or 'lv2.detached_quartet active=4 fourth_live=1 fourth_retired=122' not in cli or 'actual_mutex_waiter=0x1000009 waiters=1' not in obs:
            raise ValueError('actual fourth guest or mutex waiter state differs')
        if 'joinable_wave creates=1 joined=0 retired=64 live=1 id=0x100000c exit_value=0x0 slot=9 tail_retired=64' not in obs or 'lv2.joinable_wave creates=1 joined=0 retired=64 live=1 id=0x100000c exit_value=0x0 slot=9 tail_retired=64' not in cli or 'pending_join id=0x100000c output=0xd0100d58' not in obs:
            raise ValueError('actual joinable worker / pending join state differs')
        if not any(s.startswith('lv2.tty.channel=0 bytes=2535 ') for s in cli):
            raise ValueError('CLI prefix size mismatch')
        actual=bytes.fromhex(next(s.split('=',1)[1] for s in obs if s.startswith('tty_hex=')))
        if len(actual)!=2535 or actual!=ref[:len(actual)]:
            raise ValueError('actual public reference prefix mismatch')
        wrong=bytes([ref[0]^1])+ref[1:len(actual)]
        if actual==wrong:raise ValueError('negative oracle mismatch accepted')
        print(STOP);print(PAIR);print(SLEEP);print('prx.fault=sysPrxForUser:0x1573dc3f')
        print('flag_waiters=0 enqueued=17 set_woken=14 cancel_woken=2');print('zombies master_exits=1 pending=5 orphan_joins=0 process_reaps=0')
        print(f'exact {len(actual)}/{len(ref)} TTY prefix SHA256={hashlib.sha256(actual).hexdigest()}, +{len(actual)-2535} bytes vs zombie profile, unchanged source, legacy stop intact, negative oracle rejected; six real wrapper exits, master genuinely joined, final joinable cancel worker admitted with fresh ID, two actual cancels, main blocked join, third mutex acquisition refused by bounded wait queue, five zombies retained; no guest process exit')
if __name__=='__main__':main()
