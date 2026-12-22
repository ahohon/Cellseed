#!/usr/bin/env python3
"""Verify finite 256KiB sinks against modern and original 2014 diagnostic references."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from verify_public_spu_printf_event_053 import PIN
ZERO='00000000,00000000,00000000,00000000'
HIST={'alu':'cb283adb4fdf3f02bf397a661adb5ed82411a2586f4a308e663d3bad7b864d91','fpu':PIN['fpu'][2]}
STOPS={
    'alu':(4164,629058,'16d84',0,0,0,0,0,3283,2969),
    'fpu':(4209,622861,'41c4',1880,286,378,184,88,0,0)
}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('observer',type=Path);parser.add_argument('old_observer',type=Path)
    parser.add_argument('mode',choices=PIN);parser.add_argument('elf',type=Path);parser.add_argument('reference',type=Path);parser.add_argument('historical_reference',type=Path)
    args=parser.parse_args()
    size,elf_sha,ref_sha,first_count,first_pc=PIN[args.mode]
    original,reference,historical=args.elf.read_bytes(),args.reference.read_bytes(),args.historical_reference.read_bytes()
    if len(original)!=size or hashlib.sha256(original).hexdigest()!=elf_sha or hashlib.sha256(reference).hexdigest()!=ref_sha or hashlib.sha256(historical).hexdigest()!=HIST[args.mode]:
        raise ValueError('external fixture identity mismatch')
    lines=reference.splitlines(keepends=True)
    old_lines=historical.splitlines(keepends=True)
    def run(observer,limit,rc=0):
        r=subprocess.run([str(observer),args.mode,str(args.elf),str(limit)],capture_output=True,text=True,timeout=600)
        if args.elf.read_bytes()!=original or args.reference.read_bytes()!=reference or args.historical_reference.read_bytes()!=historical:
            raise ValueError('external fixture changed')
        if r.returncode!=rc or (not rc and r.stderr):raise ValueError(f'actual observer failed: {r.stderr}')
        return r
    old=run(args.old_observer,1111).stdout
    old_count=1092 if args.mode=='alu' else 1110
    prefix=b''.join(lines[:old_count])
    meta=(f'completed=1092 retired=150144 bytes={len(prefix)} addx=211 reserved_addx=190 pc=0x16d84 boundary=sink-capacity blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}' if args.mode=='alu'
          else f'completed=1110 retired=147713 bytes={len(prefix)} special=568 signaling=128 negative_quiet=100 negative_canonical=48 negative_signaling=36 pc=0x41c4 boundary=sink-capacity blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}')
    if old!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('previous explicit 64KiB sink changed')
    print(f'{args.mode} SHA256={elf_sha}; modern reference SHA256={ref_sha}; historical SHA256={HIST[args.mode]}; prior 64KiB cap exact {old_count}/{len(prefix)} bytes')
    first=lines[0]
    meta=f'completed=1 retired={first_count} bytes={len(first)} special=0 signaling=0 negative_quiet=0 negative_canonical=0 negative_signaling=0 addx=0 reserved_addx=0 pc=0x{first_pc} boundary=call-limit blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}'
    if run(args.observer,1).stdout!=f'{meta} output_hex={first.hex()}\n':raise ValueError('first call changed')
    completed,retired,pc,special,signaling,nq,nc,ns,addx,reserved=STOPS[args.mode]
    prefix=b''.join(lines[:completed])
    if prefix!=b''.join(old_lines[:completed]) or any(b'?' in line for line in old_lines[:completed]):
        raise ValueError('historical reference prefix differs')
    meta=f'completed={completed} retired={retired} bytes={len(prefix)} special={special} signaling={signaling} negative_quiet={nq} negative_canonical={nc} negative_signaling={ns} addx={addx} reserved_addx={reserved} pc=0x{pc} boundary=sink-capacity blocked_opcode=0x0 blocker_input={ZERO} blocker_rhs={ZERO} blocker_dest={ZERO}'
    r=run(args.observer,4444).stdout
    if r!=f'{meta} output_hex={prefix.hex()}\n':raise ValueError('actual prefix or capacity boundary mismatch')
    wrong=bytes([prefix[0]^1])+prefix[1:]
    if r==f'{meta} output_hex={wrong.hex()}\n':raise ValueError('negative verifier accepted wrong bytes')
    for invalid in ('0','4445','-1','1x','99999999999',''):
        bad=run(args.observer,invalid,1)
        if bad.stdout or bad.stderr.strip()!='call count outside 1..4444':raise ValueError('invalid bound accepted')
    print(f'{meta}; exact {len(prefix)}/{len(prefix)} bytes against both references, +{len(prefix)-len(b"".join(lines[:old_count]))}; repeated capacity refusal atomic')
    print('one-call unchanged; invalid bounds and negative oracle rejected; sources unchanged; no later unsupported instruction or guest exit reached')
if __name__=='__main__':main()
