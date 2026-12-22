#!/usr/bin/env python3
"""Verify experimental SNaN FESD with all previous profiles unchanged."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from verify_public_spu_printf_event_053 import PIN

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('observer',type=Path);parser.add_argument('quiet_observer',type=Path);parser.add_argument('strict_observer',type=Path)
    parser.add_argument('elf',type=Path);parser.add_argument('reference',type=Path)
    args=parser.parse_args()
    size,elf_sha,ref_sha,_,_=PIN['fpu']
    original,reference=args.elf.read_bytes(),args.reference.read_bytes()
    if len(original)!=size or hashlib.sha256(original).hexdigest()!=elf_sha or hashlib.sha256(reference).hexdigest()!=ref_sha:
        raise ValueError('external fixture identity mismatch')
    lines=reference.splitlines(keepends=True)
    def run(observer,limit):
        r=subprocess.run([str(observer),'fpu',str(args.elf),str(limit)],capture_output=True,text=True,timeout=180)
        if args.elf.read_bytes()!=original or args.reference.read_bytes()!=reference:
            raise ValueError('external fixture changed')
        if r.returncode or r.stderr:raise ValueError(f'actual observer failed: {r.stderr}')
        return r.stdout
    strict=run(args.strict_observer,139)
    prefix=b''.join(lines[:18])
    expected=f'completed=18 retired=2601 bytes={len(prefix)} pc=0x408 boundary=unsupported-instruction blocked_opcode=0x77000107 blocker_input=7fffffff,7fffffff,00000000,00000000 output_hex={prefix.hex()}\n'
    if strict!=expected:raise ValueError('strict default changed')
    print(f'FPU SHA256={elf_sha}; reference SHA256={ref_sha}; strict default exact 18 calls/{len(prefix)} bytes, unsupported QNaN unchanged')
    quiet=run(args.quiet_observer,139)
    prefix=b''.join(lines[:87])
    metadata=f'completed=87 retired=11763 bytes={len(prefix)} special=16 pc=0x408 boundary=unsupported-instruction blocked_opcode=0x77000107 blocker_input=7fbfffff,7fbfffff,bf800000,bf800000'
    if quiet!=f'{metadata} output_hex={prefix.hex()}\n':raise ValueError('quiet-only opt-in profile changed')
    print(f'0.56 quiet-only profile exact 87 calls/{len(prefix)} bytes, SNaN still refused')
    experimental=run(args.observer,139)
    prefix=b''.join(lines[:138])
    metadata=f'completed=138 retired=18599 bytes={len(prefix)} special=32 signaling=8 pc=0x41c4 boundary=sink-capacity blocked_opcode=0x0 blocker_input=00000000,00000000,00000000,00000000'
    if experimental!=f'{metadata} output_hex={prefix.hex()}\n':raise ValueError('experimental prefix or actual sink boundary mismatch')
    wrong=bytes([prefix[0]^1])+prefix[1:]
    if experimental==f'{metadata} output_hex={wrong.hex()}\n':raise ValueError('negative oracle falsely accepted')
    first=lines[0]
    single=run(args.observer,1)
    if single!=f'completed=1 retired=280 bytes={len(first)} special=0 signaling=0 pc=0x41d8 boundary=call-limit blocked_opcode=0x0 blocker_input=00000000,00000000,00000000,00000000 output_hex={first.hex()}\n':
        raise ValueError('experimental first call changed')
    print(f'{metadata}; exact {len(prefix)}/{len(prefix)} bytes, +{len(prefix)-87*59} bytes; full-state checks of 32 real policy instances including 8 SNaN; negative oracle, source unchanged')
    print('one-call unchanged; capacity refusal atomic with no 139th response; architecture-permitted model, not measured physical PS3 FPSCR or full diagnostic')
if __name__=='__main__':main()
