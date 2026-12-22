#!/usr/bin/env python3
"""Verify actual original FPU FRDS and next atomic invalid DFM refusal."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tests'))
from test_spu_frds_049 import round_single

SHA = '3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('emulator', type=Path)
    parser.add_argument('fpu', type=Path)
    parser.add_argument('--observer', type=Path)
    parser.add_argument('--boundary', action='store_true', help='verify the preserved 0.49 prefix in a later emulator')
    args = parser.parse_args()
    observer = args.observer or args.emulator.with_name('inspect_public_spu_frds_049' + args.emulator.suffix)
    path = args.fpu.resolve(strict=True)
    data = path.read_bytes()
    if len(data) != 30260 or hashlib.sha256(data).hexdigest() != SHA:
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
    actual = run(args.emulator, '--spu-elf-legacy-name', path, '85' if args.boundary else '100000')
    stop = 'stop=unsupported-instruction pc=0x210 opcode=0x59c08182 retired=85'
    if actual.returncode != 1 or actual.stderr or actual.stdout.splitlines() != [
            'stop=budget pc=0x210 opcode=0x00000000 retired=85' if args.boundary else stop, 'spu.r3=2146435072,0,0,0']:
        raise ValueError(f'actual CLI prefix changed: {actual.stderr}{actual.stdout}')
    a, b = 0x7ff0000000000000, 0
    out0, flags0 = round_single(a)
    out1, flags1 = round_single(b)
    if (out0, flags0, out1, flags1) != (0x7f800000, 0, 0, 0):
        raise ValueError('independent exact round oracle disagrees')
    neg_inf=0xfff0000000000000
    out_neg, flags_neg = round_single(neg_inf)
    if (out_neg, flags_neg) != (0xff800000, 0):
        raise ValueError('independent exact negative infinity oracle disagrees')
    proof = run(observer, path)
    expected = [f'entry=0xf0 prefix=68 load=exact FRDS input={a:016x}{b:016x}'
                f' result={out0:08x}00000000{out1:08x}00000000 FPSCR=00000000000028000000000000000000'
                ' sticky-only state=exact local_store=unchanged',
                f'prefix=76 FRDS input={neg_inf:016x}{b:016x} result={out_neg:08x}00000000{out1:08x}00000000'
                ' FPSCR=00000000000028000000000000000000 sticky-only state=exact local_store=unchanged', stop,
                'DFM infinity*zero explicitly refused, full state unchanged']
    bounded = expected[:-2] + [stop.replace('stop=unsupported-instruction', 'boundary'),
                              'DFM infinity*zero observed at historical boundary, not executed']
    if proof.returncode or proof.stderr or proof.stdout.splitlines() not in (expected, bounded):
        raise ValueError(f'FRDS state proof changed: {proof.stderr}{proof.stdout}')
    negative = run(observer, path, '--bad-oracle')
    if negative.returncode != 1 or negative.stderr.strip() != 'FRDS real-state oracle mismatch':
        raise ValueError('incorrect oracle accepted')
    print(f'FPU ELF SHA256={SHA}; strict profile rejected; opt-in executed original')
    print(actual.stdout.strip())
    print(proof.stdout.strip())
    print('negative oracle rejected; source bytes unchanged; no guest completion or output')


if __name__ == '__main__':
    main()
