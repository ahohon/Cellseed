#!/usr/bin/env python3
"""Build original freestanding C with a real GCC PowerPC64 backend, and run it."""
import argparse
import os
from pathlib import Path
import random
import re
import subprocess

SRC = Path(__file__).resolve().parents[1] / 'examples' / 'ppu-compiler'
MASK = (1 << 64) - 1


def run(cmd, rc=0):
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    if p.returncode != rc:
        raise RuntimeError(f'{cmd}: expected {rc}, got {p.returncode}\n{p.stdout}{p.stderr}')
    return p.stdout


def vectors():
    rows = [(0, 0, 0, 0, 0), (MASK, MASK, MASK, 0, 63), (2**63, 2, MASK, MASK, 1),
            (MASK - 4, 7, MASK, 255, 57)]
    r = random.Random(0x505055)
    rows.extend(tuple(r.getrandbits(64) for _ in range(4)) + (r.randrange(64),) for _ in range(96))
    return [row + ((row[0]*row[1] + ((row[2] & ~row[3]) >> row[4])) & MASK,) for row in rows]


def check_flags(out, emulator, assembler, linker, qemu):
    """Independent assembler encodes every Rc/OE variant; check GPR, CR0, XER."""
    sign = 1 << 63
    pairs = [(0,0), (1,1), (sign - 1,2), (sign,MASK), (sign,1), (MASK,64),
             (MASK,127), (MASK - 1,128), (1 << 62,3), (0x1234567887654321,0xdead003f)]
    rows = []
    text = ['.abiversion 2','.text','.globl _start','_start:',
            'lis 14,vectors@ha','addi 14,14,vectors@l']
    for mnemonic in ('andc','srd','mulld','mulldo'):
        for rc in (False,True):
            for a,b in pairs:
                for flags in (0x60000055,0x80000027):
                    want_flags = flags
                    if mnemonic == 'andc': value = a & ~b
                    elif mnemonic == 'srd': value = a >> (b % 128)
                    else:
                        signed = (a - (1<<64) if a & sign else a) * (b - (1<<64) if b & sign else b)
                        value = signed & MASK
                        if mnemonic == 'mulldo':
                            want_flags &= ~(1<<30)
                            if not -sign <= signed < sign:
                                want_flags |= 0xc0000000
                    # Initial CR0 is LT from cmpdi -1,0, with its input SO bit.
                    nibble = ((8 if value & sign else (4 if value else 2)) if rc else 8)
                    nibble |= ((want_flags if rc else flags) >> 31) & 1
                    rows.append((a,b,flags,want_flags,value))
                    text += [f'li 3,{len(rows)}','ld 4,0(14)','ld 5,8(14)','ld 6,16(14)','mtxer 6',
                             'li 7,-1','cmpdi 7,0',f'{mnemonic}{"." if rc else ""} 8,4,5']
                    # Observe all four CR0 bits before any other instruction records a result.
                    for bit in range(4):
                        text += [f'{"bf" if nibble & (8 >> bit) else "bt"} {bit},failed']
                    text += ['mfxer 6','ld 7,24(14)','xor. 9,6,7','bne failed','ld 7,32(14)',
                             'xor. 9,8,7','bne failed','addi 14,14,40']
    text += ['li 3,0','failed:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','vectors:']
    text += ['.quad '+','.join(hex(x) for x in row) for row in rows]
    text.append('.section .note.GNU-stack,"",@progbits')
    asm, obj, elf = out/'flags.s', out/'flags.o', out/'flags.elf'
    asm.write_text('\n'.join(text)+'\n')
    run([assembler,'-a64','-mbig','-mcell',asm,'-o',obj])
    run([linker,'-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000',
         '-T',SRC/'guest.ld','-o',elf,obj])
    result=run([emulator,'--elf',elf])
    if not result.endswith('\nppu.r3=0\n'):
        raise RuntimeError(f'flags: first failure at one-based row in r3\n{result}')
    if qemu:
        run([qemu,'-cpu','970',elf])
    print(f'flags: {len(rows)} assembler cases including all four Rc/OE multiply forms'+
          ('; agrees with QEMU PPC64/970' if qemu else ''))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--emulator', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--gcc', default=os.environ.get('PPC_GCC'))
    p.add_argument('--cross-prefix', default=os.environ.get('CROSS_COMPILE','powerpc64-linux-gnu-'))
    p.add_argument('--qemu', default=os.environ.get('PPC_QEMU'), help='optional independent qemu-ppc64')
    a = p.parse_args()
    out = a.out.resolve(); out.mkdir(parents=True,exist_ok=True)
    gcc = a.gcc or a.cross_prefix+'gcc'
    assembler, linker = (a.cross_prefix+t for t in ('as','ld'))
    print(run([gcc,'--version']).splitlines()[0])
    asm, obj = out/'slot.s', out/'slot.o'
    run([gcc,'-m64','-mbig-endian','-mcpu=cell','-mabi=elfv2','-O2','-ffreestanding',
         '-fno-stack-protector','-fno-asynchronous-unwind-tables','-S',SRC/'slot.c','-o',asm])
    run([assembler,'-a64','-mbig','-mcell',asm,'-o',obj])
    rows = vectors()
    for variant, corrupt in [('matching',False), ('wrong-last-expected',True)]:
        directory = out/variant; directory.mkdir(exist_ok=True)
        lines = []
        for i,row in enumerate(rows):
            if corrupt and i == len(rows)-1:
                row = (*row[:-1], row[-1] ^ (1 << 63))
            lines.append('.quad '+','.join(hex(x) for x in row))
        (directory/'vectors.inc').write_text('\n'.join(lines)+'\n')
        boot, elf = directory/'start.o', directory/'slot.elf'
        run([assembler,'-a64','-mbig','-mcell','--defsym',f'CASE_COUNT={len(rows)}','-I',directory,
             SRC/'start.S','-o',boot])
        run([linker,'-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000',
             '-T',SRC/'guest.ld','-o',elf,boot,obj])
        expected = len(rows) if corrupt else 0
        result = run([a.emulator.resolve(),'--elf',elf])
        if not re.fullmatch(r'stop=syscall pc=0x[0-9a-f]+ opcode=0x44000002 retired=\d+\n'
                            +f'ppu.r3={expected}\n', result):
            raise RuntimeError(f'{variant}: unexpected emulator result\n{result}')
        if a.qemu:
            run([a.qemu,'-cpu','970',elf], rc=expected)
        print(f'{variant}: {len(rows)} compiler-generated-function calls; result={expected}'+
              ('; agrees with QEMU PPC64/970' if a.qemu else ''))

    check_flags(out,a.emulator.resolve(),assembler,linker,a.qemu)

if __name__ == '__main__':
    main()
