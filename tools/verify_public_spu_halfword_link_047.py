#!/usr/bin/env python3
"""Verify unchanged pinned public SPU ELF prefixes, with real AH/BISL state proof."""
import argparse
import hashlib
from pathlib import Path
import subprocess

BASE = ('https://raw.githubusercontent.com/RPCS3/ps3autotests/'
        'b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/')
FIXTURES = (
    ('alu', 122932, 'c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f',
     'stop=unsupported-instruction pc=0x16d30 opcode=0x01e00e82 retired=163',
     'spu.r3=16777216,16777216,16777216,16777216',
     'entry=0xd0 prefix=127 load=exact AH result=00000000000000000000000000000000 next=0x290',
     'real-state AH=1 BISL=0 full-LS=unchanged'),
    ('fpu', 30260, '3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8',
     'stop=unsupported-instruction pc=0x1c8 opcode=0x59c08182 retired=67',
     'spu.r3=2117592124,2281731484,0,0',
     'entry=0xf0 prefix=40 load=exact BISL result=000000b4000000000000000000000000 next=0x290',
     'real-state AH=0 BISL=1 full-LS=unchanged'),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('emulator', type=Path)
    parser.add_argument('alu', type=Path, help=BASE + 'spu_alu/spu_alu.spu.elf')
    parser.add_argument('fpu', type=Path, help=BASE + 'spu_fpu/spu_fpu.spu.elf')
    parser.add_argument('--observer', type=Path)
    parser.add_argument('--boundary', action='store_true', help='verify the preserved 0.47 prefix in a later emulator')
    args = parser.parse_args()
    observer = args.observer or args.emulator.with_name('inspect_public_spu_halfword_link_047' + args.emulator.suffix)

    for name, length, sha, stop, regs, operation, count in FIXTURES:
        path = getattr(args, name).resolve(strict=True)
        data = path.read_bytes()
        if len(data) != length or hashlib.sha256(data).hexdigest() != sha:
            raise ValueError(f'{name} input is not the pinned public ELF')

        def run(*cmd):
            r = subprocess.run([str(x) for x in cmd], capture_output=True, text=True, timeout=60)
            if path.read_bytes() != data:
                raise ValueError(f'{name} source ELF changed')
            return r

        strict = run(args.emulator, '--spu-elf', path, '100000')
        if (strict.returncode, strict.stdout, strict.stderr.strip()) != (
                1, '', 'spu-elf: unsupported section type or attributes (index 18)'):
            raise ValueError(f'{name} strict loader boundary changed')
        budget = stop.split('retired=')[1] if args.boundary else '100000'
        expected_stop = ('stop=budget ' + stop.split(' ', 1)[1].split(' opcode=')[0] +
                         ' opcode=0x00000000 retired=' + budget) if args.boundary else stop
        actual = run(args.emulator, '--spu-elf-legacy-name', path, budget)
        if actual.returncode != 1 or actual.stderr or actual.stdout.splitlines() != [expected_stop, regs]:
            raise ValueError(f'{name} actual CLI prefix changed: {actual.stderr}{actual.stdout}')
        proof = run(observer, path)
        expected = [operation + ' state=exact local_store=unchanged', count, stop]
        bounded = expected[:-1] + [stop.replace('stop=unsupported-instruction', 'boundary')]
        if proof.returncode or proof.stderr or proof.stdout.splitlines() not in (expected, bounded):
            raise ValueError(f'{name} state proof changed: {proof.stderr}{proof.stdout}')
        negative = run(observer, path, '--bad-oracle')
        if negative.returncode != 1 or negative.stderr.strip() != 'AH/BISL real-state oracle mismatch':
            raise ValueError(f'{name} incorrect oracle accepted')
        print(f'{name} ELF SHA256={sha}; strict profile rejected; opt-in executed original')
        print(actual.stdout.strip())
        print(proof.stdout.strip())
        print('negative oracle rejected; source unchanged; no clean guest exit or output')


if __name__ == '__main__':
    main()
