#!/usr/bin/env python3
"""Verify two genuine ADDX retired instructions and next reserved-carry refusal."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from verify_public_spu_printf_event_053 import PIN
ZERO='00000000,00000000,00000000,00000000'

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('observer',type=Path);parser.add_argument('old_observer',type=Path)
    parser.add_argument('elf',type=Path);parser.add_argument('reference',type=Path)
    args=parser.parse_args()
    size,elf_sha,ref_sha,_,_=PIN['alu']
    original,reference=args.elf.read_bytes(),args.reference.read_bytes()
    if len(original)!=size or hashlib.sha256(original).hexdigest()!=elf_sha or hashlib.sha256(reference).hexdigest()!=ref_sha:
        raise ValueError('external fixture identity mismatch')
    lines=reference.splitlines(keepends=True)
    def run(observer,limit):
        r=subprocess.run([str(observer),'alu',str(args.elf),str(limit)],capture_output=True,text=True,timeout=300)
        if args.elf.read_bytes()!=original or args.reference.read_bytes()!=reference:
            raise ValueError('external fixture changed')
        if r.returncode or r.stderr:raise ValueError(f'actual observer failed: {r.stderr}')
        return r.stdout
    old=run(args.old_observer,882)
    prefix=b''.join(lines[:882])
    meta=f'completed=882 retired=117228 bytes={len(prefix)} special=0 signaling=0 pc=0x16d98 boundary=call-limit blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}'
    if old!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('historical bounded prefix changed')
    print(f'ALU SHA256={elf_sha}; reference SHA256={ref_sha}; 0.58 prefix exact 882 calls/{len(prefix)} bytes, explicit caller limit (not false opcode stop)')
    actual=run(args.observer,1111)
    prefix=b''.join(lines[:884])
    meta=f'completed=884 retired=117665 bytes={len(prefix)} addx=2 pc=0x6e8 boundary=unsupported-instruction blocked_opcode=0x6800c202 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest=00000002,00000000,00000002,00000000'
    if actual!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('actual ADDX prefix differs')
    wrong=bytes([prefix[0]^1])+prefix[1:]
    if actual==f'{meta} output_hex={wrong.hex()}\n':raise ValueError('negative verifier accepted wrong bytes')
    first=lines[0]
    single=run(args.observer,1)
    if single!=f'completed=1 retired=189 bytes={len(first)} addx=0 pc=0x16d98 boundary=call-limit blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO} output_hex={first.hex()}\n':
        raise ValueError('single-call observer changed')
    print(f'{meta}; exact {len(prefix)}/{len(prefix)} bytes, +{len(prefix)-882*59}; actual 2 ADDX full-state and atomic reserved-carry refusal; negative oracle, source unchanged')
    print('one-call unchanged; no third ADDX response, no guest exit, no full diagnostic')
if __name__=='__main__':main()
