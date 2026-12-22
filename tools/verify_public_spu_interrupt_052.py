#!/usr/bin/env python3
"""Verify actual original ALU interrupt mailbox and explicit host M lifecycle."""
import argparse
import hashlib
from pathlib import Path
import subprocess

SHA='c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('emulator',type=Path)
    parser.add_argument('alu',type=Path)
    parser.add_argument('--observer',type=Path)
    args=parser.parse_args()
    observer=args.observer or args.emulator.with_name('inspect_public_spu_interrupt_052'+args.emulator.suffix)
    path=args.alu.resolve(strict=True)
    data=path.read_bytes()
    if len(data)!=122932 or hashlib.sha256(data).hexdigest()!=SHA:
        raise ValueError('input is not pinned public ELF')

    def run(*cmd):
        r=subprocess.run([str(x) for x in cmd],capture_output=True,text=True,timeout=60)
        if path.read_bytes()!=data:raise ValueError('source ELF changed')
        return r

    strict=run(args.emulator,'--spu-elf',path,'100000')
    if (strict.returncode,strict.stdout,strict.stderr.strip())!=(1,'','spu-elf: unsupported section type or attributes (index 18)'):
        raise ValueError('strict loader boundary changed')
    actual=run(args.emulator,'--spu-elf-legacy-name',path,'100000')
    expected=['stop=unsupported-instruction pc=0x16d30 opcode=0x01e00e82 retired=163',
              'spu.r3=16777216,16777216,16777216,16777216']
    if actual.returncode!=1 or actual.stderr or actual.stdout.splitlines()!=expected:
        raise ValueError(f'provider-free CLI boundary changed: {actual.stderr}{actual.stdout}')
    proof=run(observer,path)
    expected_proof=[
        'entry=0xd0 prefix=185 load=exact WRCH30_pending=1 M_status=1 M_mask=0 request_epochs=0 state=exact local_store=unchanged',
        'ordinary-drain=0x0003ccb0 DSYNC retired=1 privileged-drain=0x01000000 M_mask=1 M_status_after_W1C=0 request_epochs=1 no delivered IRQ',
        'stop=channel-wait pc=0x16d8c opcode=0x01a00e83 retired=186 channel=29',
        'host-writes=0 inbound-count=0 outbound-count=0 interrupt-count=0 no host response, DMA, output, exit',
    ]
    if proof.returncode or proof.stderr or proof.stdout.splitlines()!=expected_proof:
        raise ValueError(f'explicit host proof changed: {proof.stderr}{proof.stdout}')
    negative=run(observer,path,'--bad-oracle')
    if negative.returncode!=1 or negative.stderr.strip()!='WRCH30 privileged drain oracle mismatch':
        raise ValueError('incorrect oracle accepted')
    print(f'ALU ELF SHA256={SHA}; strict profile rejected; provider-free CLI unchanged')
    print(actual.stdout.strip())
    print(proof.stdout.strip())
    print('negative oracle rejected; source bytes unchanged; observer is not a guest completion')


if __name__=='__main__':main()
