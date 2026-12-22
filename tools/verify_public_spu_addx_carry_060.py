#!/usr/bin/env python3
"""Verify explicit ADDX LSB-only profile against pinned current and 2014 PS3-derived references."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from verify_public_spu_printf_event_053 import PIN
ZERO='00000000,00000000,00000000,00000000'
HISTORICAL_SHA='cb283adb4fdf3f02bf397a661adb5ed82411a2586f4a308e663d3bad7b864d91'

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('observer',type=Path);parser.add_argument('strict_observer',type=Path)
    parser.add_argument('elf',type=Path);parser.add_argument('reference',type=Path);parser.add_argument('historical_reference',type=Path)
    args=parser.parse_args()
    size,elf_sha,ref_sha,_,_=PIN['alu']
    original,reference,historical=args.elf.read_bytes(),args.reference.read_bytes(),args.historical_reference.read_bytes()
    if len(original)!=size or hashlib.sha256(original).hexdigest()!=elf_sha or hashlib.sha256(reference).hexdigest()!=ref_sha or hashlib.sha256(historical).hexdigest()!=HISTORICAL_SHA:
        raise ValueError('external fixture identity mismatch')
    lines=reference.splitlines(keepends=True)
    old_lines=historical.splitlines(keepends=True)
    if lines[:1111]!=old_lines[:1111] or any(b'?' in line for line in old_lines[:1111]):
        raise ValueError('historical PS3 reference prefix not confirmed')
    def run(observer,limit):
        r=subprocess.run([str(observer),'alu',str(args.elf),str(limit)],capture_output=True,text=True,timeout=300)
        if args.elf.read_bytes()!=original or args.reference.read_bytes()!=reference or args.historical_reference.read_bytes()!=historical:
            raise ValueError('external fixture changed')
        if r.returncode or r.stderr:raise ValueError(f'actual observer failed: {r.stderr}')
        return r.stdout
    strict=run(args.strict_observer,1111)
    prefix=b''.join(lines[:884])
    meta=f'completed=884 retired=117665 bytes={len(prefix)} addx=2 pc=0x6e8 boundary=unsupported-instruction blocked_opcode=0x6800c202 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest=00000002,00000000,00000002,00000000'
    if strict!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('strict default changed')
    print(f'ALU SHA256={elf_sha}; current ref SHA256={ref_sha}; historical ref SHA256={HISTORICAL_SHA}; strict884/52166 exact unchanged')
    print('2014 PS3-derived and current pinned references first 1111 lines byte-identical, no missing ? entries')
    actual=run(args.observer,1111)
    prefix=b''.join(lines[:1092])
    if prefix!=b''.join(old_lines[:1092]):raise ValueError('independent historical prefix mismatch')
    meta=f'completed=1092 retired=150144 bytes={len(prefix)} addx=211 reserved_addx=190 pc=0x16d84 boundary=sink-capacity blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}'
    if actual!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('experimental ADDX prefix differs')
    wrong=bytes([prefix[0]^1])+prefix[1:]
    if actual==f'{meta} output_hex={wrong.hex()}\n':raise ValueError('negative verifier accepted wrong bytes')
    first=lines[0]
    single=run(args.observer,1)
    if single!=f'completed=1 retired=189 bytes={len(first)} addx=0 reserved_addx=0 pc=0x16d98 boundary=call-limit blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO} output_hex={first.hex()}\n':
        raise ValueError('single-call observer changed')
    print(f'{meta}; exact {len(prefix)}/{len(prefix)} bytes against both references, +{len(prefix)-52166}; 211 real ADDX checks including 190 reserved inputs')
    print('one-call unchanged; capacity refusal atomic, 1093rd call produces no response, no guest exit, sources unchanged; not universal reserved behavior')
if __name__=='__main__':main()
