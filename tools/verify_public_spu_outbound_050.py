#!/usr/bin/env python3
"""Verify original ALU guest outbound word and explicit host drain."""
import argparse
import hashlib
from pathlib import Path
import subprocess

SHA = 'c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('emulator', type=Path)
    parser.add_argument('alu', type=Path)
    parser.add_argument('--observer', type=Path)
    args = parser.parse_args()
    observer = args.observer or args.emulator.with_name('inspect_public_spu_outbound_050' + args.emulator.suffix)
    path = args.alu.resolve(strict=True)
    data = path.read_bytes()
    if len(data) != 122932 or hashlib.sha256(data).hexdigest() != SHA:
        raise ValueError('input is not pinned public ELF')

    def run(*cmd):
        r = subprocess.run([str(x) for x in cmd], capture_output=True, text=True, timeout=60)
        if path.read_bytes() != data:
            raise ValueError('source ELF changed')
        return r

    strict = run(args.emulator, '--spu-elf', path, '100000')
    if (strict.returncode, strict.stdout, strict.stderr.strip()) != (
            1, '', 'spu-elf: unsupported section type or attributes (index 18)'):
        raise ValueError('strict loader boundary changed')
    actual = run(args.emulator, '--spu-elf-legacy-name', path, '100000')
    expected = ['stop=unsupported-instruction pc=0x16d30 opcode=0x01e00e82 retired=163',
                'spu.r3=16777216,16777216,16777216,16777216']
    if actual.returncode != 1 or actual.stderr or actual.stdout.splitlines() != expected:
        raise ValueError(f'provider-free CLI boundary changed: {actual.stderr}{actual.stdout}')
    proof = run(observer, path)
    expected_proof = [
        'entry=0xd0 prefix=183 load=exact explicit-inbound-capacity=4 outbound-capacity=1 host-writes=0 WRCH28_pending=1 state=exact local_store=unchanged',
        'stop=unsupported-instruction pc=0x16d84 opcode=0x00600000 retired=184',
        'host-drain=0x0003ccb0 outbound-count=0 inbound-count=0 no host response, no DMA, no output, no exit',
    ]
    bounded = expected_proof[:1] + [expected_proof[1].replace('stop=unsupported-instruction', 'boundary')] + expected_proof[2:]
    if proof.returncode or proof.stderr or proof.stdout.splitlines() not in (expected_proof, bounded):
        raise ValueError(f'explicit host proof changed: {proof.stderr}{proof.stdout}')
    negative = run(observer, path, '--bad-oracle')
    if negative.returncode != 1 or negative.stderr.strip() != 'WRCH real-state oracle mismatch':
        raise ValueError('incorrect oracle accepted')
    print(f'ALU ELF SHA256={SHA}; strict profile rejected; provider-free CLI unchanged')
    print(actual.stdout.strip())
    print(proof.stdout.strip())
    print('negative oracle rejected; source bytes unchanged; observer is not a guest completion')


if __name__ == '__main__':
    main()
