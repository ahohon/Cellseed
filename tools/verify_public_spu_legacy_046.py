#!/usr/bin/env python3
"""Verify two unchanged pinned public SPU ELFs through real standalone entry.

No fixture downloads, edits, output injection, or fabricated exit. A real
unsupported instruction is expected after each independently checked prefix.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess

BASE = ('https://raw.githubusercontent.com/RPCS3/ps3autotests/'
        'b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/')
FIXTURES = (
    ('alu', 122932, 'c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f',
     'stop=unsupported-instruction pc=0x28c opcode=0x19008182 retired=127',
     'spu.r3=0,0,0,0',
     'entry=0xd0 prefix=72 load=exact ROTQBY_count=0 result=00000000000000010000000200000003',
     'ROTQBY real-state checks=6 nonzero-count=0 full-LS=unchanged'),
    ('fpu', 30260, '3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8',
     'stop=unsupported-instruction pc=0xb0 opcode=0x35200180 retired=40',
     'spu.r3=656,0,4294967295,4294967295',
     'entry=0xf0 prefix=36 load=exact ROTQBY_count=4 result=0000029000000000ffffffffffffffff',
     'ROTQBY real-state checks=1 nonzero-count=1 full-LS=unchanged'),
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('emulator', type=Path)
    parser.add_argument('alu', type=Path, help=BASE + 'spu_alu/spu_alu.spu.elf')
    parser.add_argument('fpu', type=Path, help=BASE + 'spu_fpu/spu_fpu.spu.elf')
    parser.add_argument('--observer', type=Path)
    parser.add_argument('--boundary', action='store_true', help='verify the preserved 0.46 prefix in a later emulator')
    args = parser.parse_args()
    observer = args.observer or args.emulator.with_name('inspect_public_spu_legacy_046' + args.emulator.suffix)

    for name, length, sha, stop, regs, rotation, count in FIXTURES:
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
        expected = [rotation + ' state=exact local_store=unchanged', count, stop]
        bounded = expected[:-1] + [stop.replace('stop=unsupported-instruction', 'boundary')]
        if proof.returncode or proof.stderr or proof.stdout.splitlines() not in (expected, bounded):
            raise ValueError(f'{name} state proof changed: {proof.stderr}{proof.stdout}')
        negative = run(observer, path, '--bad-oracle')
        if negative.returncode != 1 or negative.stderr.strip() != 'ROTQBY real-state oracle mismatch':
            raise ValueError(f'{name} incorrect oracle accepted')
        print(f'{name} ELF SHA256={sha}; strict profile rejected; opt-in executed original')
        print(actual.stdout.strip())
        print(proof.stdout.strip())
        print('negative oracle rejected; source unchanged; no clean guest exit or output')


if __name__ == '__main__':
    main()
