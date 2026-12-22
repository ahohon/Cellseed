#!/usr/bin/env python3
"""Verify four actual FESD operations and next provider-free channel refusal."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tests'))
from test_spu_fesd_052 import extend_single

SHA='3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('emulator',type=Path)
    parser.add_argument('fpu',type=Path)
    parser.add_argument('--observer',type=Path)
    args=parser.parse_args()
    observer=args.observer or args.emulator.with_name('inspect_public_spu_fesd_052'+args.emulator.suffix)
    path=args.fpu.resolve(strict=True)
    data=path.read_bytes()
    if len(data)!=30260 or hashlib.sha256(data).hexdigest()!=SHA:
        raise ValueError('input is not pinned public ELF')

    def run(*cmd):
        r=subprocess.run([str(x) for x in cmd],capture_output=True,text=True,timeout=60)
        if path.read_bytes()!=data:raise ValueError('source ELF changed')
        return r

    strict=run(args.emulator,'--spu-elf',path,'100000')
    if (strict.returncode,strict.stdout,strict.stderr.strip())!=(1,'','spu-elf: unsupported section type or attributes (index 18)'):
        raise ValueError('strict loader boundary changed')
    actual=run(args.emulator,'--spu-elf-legacy-name',path,'100000')
    stop='stop=unsupported-instruction pc=0x4170 opcode=0x01e00e82 retired=254'
    if actual.returncode!=1 or actual.stderr or actual.stdout.splitlines()!=[stop,'spu.r3=16777216,16777216,16777216,16777216']:
        raise ValueError(f'actual CLI prefix changed: {actual.stderr}{actual.stdout}')
    result=extend_single(0)
    if result!=0:raise ValueError('independent exact widening oracle disagrees')
    proof=run(observer,path)
    expected=[f'prefix={n} pc=0x{pc:x} FESD +0/+0 result={result:016x}{result:016x}'
              ' FPSCR=0000000000002c000000000000000000 state=exact local_store=unchanged'
              for n,pc in zip((225,232,239,246),(0x408,0x424,0x440,0x45c))]
    expected += [stop,'RCHCNT channel29 provider-free explicitly refused, full state unchanged']
    if proof.returncode or proof.stderr or proof.stdout.splitlines()!=expected:
        raise ValueError(f'FESD state proof changed: {proof.stderr}{proof.stdout}')
    negative=run(observer,path,'--bad-oracle')
    if negative.returncode!=1 or negative.stderr.strip()!='FESD real-state oracle mismatch':
        raise ValueError('incorrect oracle accepted')
    print(f'FPU ELF SHA256={SHA}; strict profile rejected; opt-in executed original')
    print(actual.stdout.strip())
    print(proof.stdout.strip())
    print('negative oracle rejected; source bytes unchanged; no guest completion or output')


if __name__=='__main__':main()
