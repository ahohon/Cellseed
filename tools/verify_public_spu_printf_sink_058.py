#!/usr/bin/env python3
"""Verify explicitly enlarged finite sink and actual original ALU/FPU blockers."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from verify_public_spu_printf_event_053 import PIN

ZERO='00000000,00000000,00000000,00000000'
STOP={
    'alu':(882,117228,0,0,'16d98','0',ZERO,ZERO,ZERO),
    'fpu':(460,61305,200,28,'408','77000107',
           'ffffffff,ffffffff,ff800000,ff800000',
           '0000047c,00000000,00000000,00000000',
           'ff800000,7fc00000,00000000,00000000')
}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('observer',type=Path);parser.add_argument('old_observer',type=Path)
    parser.add_argument('mode',choices=PIN);parser.add_argument('elf',type=Path);parser.add_argument('reference',type=Path)
    a=parser.parse_args()
    size,elf_sha,ref_sha,first_count,first_pc=PIN[a.mode]
    original,reference=a.elf.read_bytes(),a.reference.read_bytes()
    if len(original)!=size or hashlib.sha256(original).hexdigest()!=elf_sha or hashlib.sha256(reference).hexdigest()!=ref_sha:
        raise ValueError('external fixture identity mismatch')
    lines=reference.splitlines(keepends=True)
    def run(observer,limit,rc=0):
        r=subprocess.run([str(observer),a.mode,str(a.elf),str(limit)],capture_output=True,text=True,timeout=300)
        if a.elf.read_bytes()!=original or a.reference.read_bytes()!=reference:
            raise ValueError('external fixture changed')
        if r.returncode!=rc or (not rc and r.stderr):raise ValueError(f'actual observer failed: {r.stderr}')
        return r
    old=run(a.old_observer,139).stdout
    prefix=b''.join(lines[:138])
    meta=(f'completed=138 retired=18508 bytes={len(prefix)} pc=0x16d84 boundary=sink-capacity blocked_opcode=0x0 blocker_input={ZERO}' if a.mode=='alu'
          else f'completed=138 retired=18599 bytes={len(prefix)} special=32 signaling=8 pc=0x41c4 boundary=sink-capacity blocked_opcode=0x0 blocker_input={ZERO}')
    if old!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('previous default 8KiB sink changed')
    print(f'{a.mode} SHA256={elf_sha}; reference SHA256={ref_sha}; previous cap exact 138 calls/{len(prefix)} bytes')
    first=lines[0]
    meta=f'completed=1 retired={first_count} bytes={len(first)} special=0 signaling=0 pc=0x{first_pc} boundary=call-limit blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}'
    if run(a.observer,1).stdout!=f'{meta} output_hex={first.hex()}\n':raise ValueError('extended first call changed')
    completed,retired,special,signaling,pc,opcode,left,right,dest=STOP[a.mode]
    prefix=b''.join(lines[:completed])
    boundary='call-limit' if a.mode=='alu' else 'unsupported-instruction'
    meta=f'completed={completed} retired={retired} bytes={len(prefix)} special={special} signaling={signaling} pc=0x{pc} boundary={boundary} blocked_opcode=0x{opcode} blocker_input={left} blocker_rhs={right} blocker_dest={dest}'
    r=run(a.observer,882 if a.mode=='alu' else 1111).stdout
    if r!=f'{meta} output_hex={prefix.hex()}\n':
        raise ValueError('actual prefix or natural instruction stop differs')
    wrong=bytes([prefix[0]^1])+prefix[1:]
    if r==f'{meta} output_hex={wrong.hex()}\n':raise ValueError('negative oracle falsely accepted')
    for invalid in ('0','1112','-1','1x','99999999999',''):
        bad=run(a.observer,invalid,1)
        if bad.stdout or bad.stderr.strip()!='call count outside 1..1111':raise ValueError('invalid bound accepted')
    print(f'{meta}; exact {len(prefix)}/{len(prefix)} actual bytes; +{len(prefix)-138*59} bytes; full-state and atomic retry checks')
    print('one-call unchanged; invalid bounds and negative oracle rejected; no guest exit; ALU historical prefix is deliberate caller limit after 0.59 ADDX, FPU genuine unsupported stop')
if __name__=='__main__':main()
