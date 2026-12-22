#!/usr/bin/env python3
"""Compare actual six-context public homebrew TTY with pinned reference bytes."""
import argparse,hashlib,os,subprocess,tempfile
from pathlib import Path
ELF_SHA='f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4'
EXPECTED_SHA='5f9051f574a9ad8094f45864cd5eccfd37580b0afdd65172564402d3372d26a2'
STOP='stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=176612'
def verify(exe,elf,expected,observer):
    exe=exe.resolve(strict=True);observer=observer.resolve(strict=True)
    raw=elf.read_bytes();ref=expected.read_bytes()
    if len(raw)!=93304 or hashlib.sha256(raw).hexdigest()!=ELF_SHA:raise ValueError('ELF identity mismatch')
    if len(ref)!=2790 or hashlib.sha256(ref).hexdigest()!=EXPECTED_SHA:raise ValueError('reference identity mismatch')
    with tempfile.TemporaryDirectory() as d:
        path=Path(d)/'sys_event_flag.ppu.elf';path.write_bytes(raw)
        def run(args,code):
            r=subprocess.run(args,cwd=d,capture_output=True,text=True,timeout=30)
            if r.returncode!=code or r.stderr or os.listdir(d)!=[path.name] or path.read_bytes()!=raw:
                raise ValueError(f'host state or return mismatch: {r.stderr}')
            return r.stdout.splitlines()
        cli=run([exe,'--lv2-cell-page-thread-fourth-sibling-sync',path,'5000000'],1)
        obs=run([observer],0)
        if STOP not in cli or STOP not in obs or 'prx.fault=sysPrxForUser:0x24a1ea07' not in cli or 'prx.fault=sysPrxForUser:0x24a1ea07' not in obs:
            raise ValueError('unexpected natural stop')
        if any(s.startswith('lv2.exit_status=') for s in cli+obs):raise ValueError('unexpected exit')
        if 'pair main=175326 worker=1077 creates=5 blocked_joins=1 joins=0 exits=0 live_worker=1 nested=79 nested_live=1 sibling=46 sibling_live=1 third=46 third_live=1 fourth=38 fourth_live=1 last_context=1' not in obs:
            raise ValueError('Genuine sibling worker evidence missing')
        if not any(s.startswith('lv2.tty.channel=0 bytes=1881 ') for s in cli):raise ValueError('CLI TTY count differs')
        line=next(s for s in obs if s.startswith('tty_hex='))
        actual=bytes.fromhex(line.split('=',1)[1])
        if len(actual)!=1881 or actual!=ref[:len(actual)]:
            mismatch=next((i for i,(a,b) in enumerate(zip(actual,ref)) if a!=b),None)
            raise ValueError(f'actual prefix differs: bytes={len(actual)} first_mismatch={mismatch}')
        accepted=next(s for s in obs if s.startswith('accepted_create '))
        refused=next(s for s in obs if s.startswith('refused_create '))
        if not accepted.startswith('accepted_create caller=0x1000002 ') or 'arg=0x3 ' not in accepted or 'priority=1503 stack=4096 flags=1' not in accepted:
            raise ValueError('actual accepted create arguments differ')
        if not refused.startswith('refused_create caller=0x1000002 ') or 'arg=0x4 ' not in refused or 'priority=1504 stack=4096 flags=1' not in refused:
            raise ValueError('actual refused create arguments differ')
        sleep='sleep caller=0x1000003 seconds=1 deadline_us=1000001 pending=1 completed=0 virtual_us=1'
        if sleep not in obs or 'lv2.sleep enqueued=1 completed=0 immediate=0 pending=1 last_caller=0x1000003 seconds=1 deadline_us=1000001' not in cli:
            raise ValueError('actual sleep registration differs')
        if "flag_waiters=2 enqueued=3 set_woken=0 cancel_woken=0" not in obs:raise ValueError("actual queued waits differ")
        print(STOP);print('prx.fault=sysPrxForUser:0x24a1ea07');print(accepted);print(refused);print(sleep)
        print('pair main=175326 worker=1077 creates=5 blocked_joins=1 joins=0 exits=0 live_worker=1 nested=79 nested_live=1 sibling=46 sibling_live=1 third=46 third_live=1 fourth=38 fourth_live=1 last_context=1')
        print(f'PASS: exact {len(actual)}/{len(ref)} TTY bytes SHA256={hashlib.sha256(actual).hexdigest()}; actual new bytes vs 0.51={len(actual)-1881}; five workers created, next sibling create refused; no guest exit')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('emulator',type=Path);p.add_argument('elf',type=Path);p.add_argument('expected',type=Path);p.add_argument('--observer',type=Path);a=p.parse_args()
    try:verify(a.emulator,a.elf,a.expected,a.observer or a.emulator.with_name('inspect_public_fourth_sibling_sync'+a.emulator.suffix))
    except (OSError,ValueError,StopIteration,subprocess.SubprocessError) as e:p.exit(1,f'public fourth-sibling sync verification: {e}\n')
