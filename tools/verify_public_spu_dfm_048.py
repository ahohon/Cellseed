#!/usr/bin/env python3
"""Pin original public ALU/FPU ELFs; verify exact actual DFM overflow/zero."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tests'))
from test_spu_dfm_048 import multiply

ALU_SHA = 'c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f'
FPU_SHA = '3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('emulator', type=Path)
    parser.add_argument('alu', type=Path)
    parser.add_argument('fpu', type=Path)
    parser.add_argument('--observer', type=Path)
    parser.add_argument('--boundary', action='store_true', help='verify the preserved 0.48 FPU prefix in a later emulator')
    args = parser.parse_args()
    observer = args.observer or args.emulator.with_name('inspect_public_spu_dfm_048' + args.emulator.suffix)

    fixtures = (
        ('alu', args.alu.resolve(strict=True), 122932, ALU_SHA,
         'stop=unsupported-instruction pc=0x16d30 opcode=0x01e00e82 retired=163',
         'spu.r3=16777216,16777216,16777216,16777216'),
        ('fpu', args.fpu.resolve(strict=True), 30260, FPU_SHA,
         'stop=unsupported-instruction pc=0x1cc opcode=0x77200104 retired=68',
         'spu.r3=2117592124,2281731484,0,0'),
    )
    for name, path, length, sha, stop, regs in fixtures:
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
        bounded_fpu = args.boundary and name == 'fpu'
        budget = '68' if bounded_fpu else '100000'
        expected_stop = 'stop=budget pc=0x1cc opcode=0x00000000 retired=68' if bounded_fpu else stop
        actual = run(args.emulator, '--spu-elf-legacy-name', path, budget)
        if actual.returncode != 1 or actual.stderr or actual.stdout.splitlines() != [expected_stop, regs]:
            raise ValueError(f'{name} actual CLI prefix changed: {actual.stderr}{actual.stdout}')
        print(f'{name} ELF SHA256={sha}; strict profile rejected; opt-in executed original')
        print(actual.stdout.strip())
        if name == 'alu':
            print('RCHCNT channel 29 remains explicitly unsupported; no fabricated mailbox state')
            continue
        a, b = 0x7e37e43c8800759c, 0
        expected0, flags0 = multiply(a, a)
        expected1, flags1 = multiply(b, b)
        if (expected0, flags0, expected1, flags1) != (0x7ff0000000000000, 0x2800, 0, 0):
            raise ValueError('independent exact multiply oracle disagrees')
        proof = run(observer, path)
        expected = [f'entry=0xf0 prefix=67 load=exact DFM input_a={a:016x}{b:016x} input_b={a:016x}{b:016x}'
                    f' result={expected0:016x}{expected1:016x} FPSCR=00000000{flags0:08x}{flags1:08x}00000000'
                    ' state=exact local_store=unchanged', stop]
        bounded = expected[:-1] + [stop.replace('stop=unsupported-instruction', 'boundary')]
        if proof.returncode or proof.stderr or proof.stdout.splitlines() not in (expected, bounded):
            raise ValueError(f'{name} state proof changed: {proof.stderr}{proof.stdout}')
        negative = run(observer, path, '--bad-oracle')
        if negative.returncode != 1 or negative.stderr.strip() != 'DFM real-state oracle mismatch':
            raise ValueError(f'{name} incorrect oracle accepted')
        print(proof.stdout.strip())
        print('negative oracle rejected; source unchanged; no clean guest exit or output')


if __name__ == '__main__':
    main()
