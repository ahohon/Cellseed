#!/usr/bin/env python3
"""Verify distinct negative signaling NaN profile on pinned FPU original."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from verify_public_spu_printf_event_053 import PIN
ZERO='00000000,00000000,00000000,00000000'

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('observer',type=Path);parser.add_argument('old_observer',type=Path)
    parser.add_argument('elf',type=Path);parser.add_argument('reference',type=Path);parser.add_argument('historical_reference',type=Path)
    args=parser.parse_args()
    size,elf_sha,ref_sha,_,_=PIN['fpu']
    original,reference,historical=args.elf.read_bytes(),args.reference.read_bytes(),args.historical_reference.read_bytes()
    if len(original)!=size or hashlib.sha256(original).hexdigest()!=elf_sha or hashlib.sha256(reference).hexdigest()!=ref_sha or hashlib.sha256(historical).hexdigest()!=ref_sha:
        raise ValueError('external fixture identity mismatch')
    if reference!=historical:raise ValueError('historical 2014 FPU reference differs')
    lines=reference.splitlines(keepends=True)
    def run(observer,limit):
        r=subprocess.run([str(observer),'fpu',str(args.elf),str(limit)],capture_output=True,text=True,timeout=300)
        if args.elf.read_bytes()!=original or args.reference.read_bytes()!=reference or args.historical_reference.read_bytes()!=historical:
            raise ValueError('external fixture changed')
        if r.returncode or r.stderr:raise ValueError(f'actual observer failed: {r.stderr}')
        return r.stdout
    old=run(args.old_observer,1111)
    prefix=b''.join(lines[:549])
    meta=f'completed=549 retired=73134 bytes={len(prefix)} special=264 signaling=56 negative_quiet=16 negative_canonical=8 pc=0x600 boundary=unsupported-instruction blocked_opcode=0x77000107 blocker_input=ffbfffff,ffbfffff,3f800000,3f800000 blocker_rhs=00000674,00000000,00000000,00000000 blocker_dest=3f800000,bf800000,00000000,80000000'
    if old!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('prior negative-quiet policy changed')
    print(f'FPU SHA256={elf_sha}; current and historical reference SHA256={ref_sha}; prior negative-quiet 549/{len(prefix)} exact unchanged')
    actual=run(args.observer,1111)
    prefix=b''.join(lines[:1110])
    meta=f'completed=1110 retired=147713 bytes={len(prefix)} special=568 signaling=128 negative_quiet=100 negative_canonical=48 negative_signaling=36 pc=0x41c4 boundary=sink-capacity blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}'
    if actual!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('negative signaling NaN prefix differs')
    wrong=bytes([prefix[0]^1])+prefix[1:]
    if actual==f'{meta} output_hex={wrong.hex()}\n':raise ValueError('negative verifier accepted wrong bytes')
    first=lines[0]
    single=run(args.observer,1)
    if single!=f'completed=1 retired=280 bytes={len(first)} special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 pc=0x41d8 boundary=call-limit blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO} output_hex={first.hex()}\n':
        raise ValueError('single-call observer changed')
    print(f'{meta}; exact {len(prefix)}/{len(prefix)} bytes, +{len(prefix)-549*59}; actual 568 FESD full-state witnesses including 36 negative SNaN; both refs unchanged, negative oracle rejected')
    print('one-call unchanged; capacity refusal atomic with no 1111th response; no guest exit, no physical FPSCR measurement, no full diagnostic')
if __name__=='__main__':main()
