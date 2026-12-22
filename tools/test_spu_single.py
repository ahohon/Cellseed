#!/usr/bin/env python3
"""Compile project-owned C and assembly, then exercise the untouched SPU ELF."""
import argparse
import hashlib
from pathlib import Path
import subprocess


def run(*args):
    return subprocess.run([str(x) for x in args], check=True, text=True, capture_output=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('compiler', 'assembler', 'linker', 'emulator', 'state-check', 'out'):
        parser.add_argument('--' + key, required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    out = Path(args.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    caller = out / 'caller.o'
    run(args.assembler, root / 'tests/spu_compare_caller.S', '-o', caller)
    for level in ('O2', 'Os'):
        asm = out / ('single-' + level + '.s')
        obj = asm.with_suffix('.o')
        elf = asm.with_suffix('.elf')
        run(args.compiler, '-' + level, '-ffreestanding', '-fno-builtin', '-S',
            root / 'tests/spu_compare.c', '-o', asm)
        run(args.assembler, asm, '-o', obj)
        run(args.linker, '-Ttext=0x100', '-Tdata=0x3000', '-e', '_start', caller, obj, '-o', elf)
        assembly = asm.read_text()
        for op in ('fcgt', 'fcmgt', 'fceq', 'fcmeq', 'fm', 'selb'):
            if '\t' + op + '\t' not in assembly:
                raise RuntimeError(f'{level}: compiler did not emit {op}')
        cli = run(args.emulator, '--spu-elf', elf).stdout
        if 'stop=stop-and-signal pc=0x164 opcode=0x00002123 retired=40 signal=8483' not in cli.splitlines():
            raise RuntimeError(f'{level}: unexpected CLI output: {cli}')
        if 'spu.r3=2139095041,8388607,4286578688,1065353216' not in cli.splitlines():
            raise RuntimeError(f'{level}: unexpected CLI result: {cli}')
        print(level, 'ELF SHA-256', hashlib.sha256(elf.read_bytes()).hexdigest())
        print(cli, end='')
        print(run(args.state_check, elf).stdout, end='')


if __name__ == '__main__':
    main()
