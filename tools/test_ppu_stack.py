#!/usr/bin/env python3
"""Exercise nested original C with GCC, guest-owned stack, and optional QEMU."""
import argparse
import os
from pathlib import Path
import random
import re
from test_ppu_compiler import run

SRC = Path(__file__).resolve().parents[1] / 'examples' / 'ppu-stack'
MASK = (1 << 64) - 1


def samples():
    rng = random.Random(0x5aacca11)
    triples = [(0, 0, 0), (MASK, MASK, 1), (1 << 63, 2, 2), (MASK, 2, MASK)]
    triples += [tuple(rng.getrandbits(64) for _ in range(3)) for _ in range(96)]
    for x, y, i in triples:
        slots = [x, y, (x + y) & MASK, x ^ y]
        old = slots[i % 4]
        slots[i % 4] ^= (y + 1) & MASK
        yield (x, y, i, (sum(slots) + old) & MASK)


def check_masks(out, assembler, linker, emulator, qemu):
    # Encode with the independent assembler, then cross-check the tricky wrap
    # and split-field cases in an independent PPC64 runner using the same ELF.
    fields = [(0,0),(0,63),(1,63),(2,63),(31,31),(31,32),(32,30),(32,31),(32,32),
              (32,33),(33,33),(47,60),(62,1),(62,2),(63,0),(63,63)]
    text = ['.abiversion 2','.text','.globl _start','_start:',
            'lis 14,data@ha','addi 14,14,data@l','li 9,-1','mtxer 9']
    rows = []
    for sh,mb in fields:
        for value in (0x825790ae430b69f1,MASK):
            end = 63-sh
            selected = range(mb,end+1) if mb<=end else [*range(mb,64),*range(0,end+1)]
            expected = sum((((value << sh) | (value >> (64-sh))) >> (63-i) & 1) << (63-i)
                           for i in selected)
            nibble = (8 if expected>>63 else (4 if expected else 2)) | 1
            rows.append((value,expected))
            text += [f'li 3,{len(rows)}','ld 4,0(14)',f'rldic. 5,4,{sh},{mb}']
            for i in range(4):
                text.append(f'{"bf" if nibble & (8 >> i) else "bt"} {i},done')
            text += ['ld 6,8(14)','xor. 7,5,6','bne done','addi 14,14,16']
    text += ['li 3,0','done:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    text += ['.quad '+','.join(map(hex,row)) for row in rows]
    text.append('.section .note.GNU-stack,"",@progbits')
    asm, obj, elf = out/'masks.s', out/'masks.o', out/'masks.elf'
    asm.write_text('\n'.join(text)+'\n')
    run([assembler,'-a64','-mbig','-mcell',asm,'-o',obj])
    run([linker,'-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000',
         '-T',SRC.parent/'ppu-compiler'/'guest.ld','-o',elf,obj])
    raw=run([emulator,'--elf',elf])
    if not raw.endswith('\nppu.r3=0\n'):
        raise RuntimeError(f'mask ELF disagrees with oracle\n{raw}')
    if qemu: run([qemu,'-cpu','970',elf])
    print(f'{len(rows)} GNU-as rotate mask/CR0 cases passed'+(' on both runners' if qemu else ''))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--emulator', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--gcc', default=os.environ.get('PPC_GCC'))
    p.add_argument('--cross-prefix', default=os.environ.get('CROSS_COMPILE','powerpc64-linux-gnu-'))
    p.add_argument('--qemu', default=os.environ.get('PPC_QEMU'))
    a = p.parse_args()
    out = a.out.resolve(); out.mkdir(parents=True, exist_ok=True)
    gcc = a.gcc or a.cross_prefix+'gcc'
    assembler, linker = (a.cross_prefix+t for t in ('as','ld'))
    print(run([gcc, '--version']).splitlines()[0])
    objects = []
    for unit in ('frame','update'):
        asm, obj = out/(unit+'.s'), out/(unit+'.o')
        run([gcc,'-m64','-mbig-endian','-mcpu=cell','-mabi=elfv2','-O2','-ffreestanding',
             '-fno-stack-protector','-fno-asynchronous-unwind-tables','-S',SRC/(unit+'.c'),'-o',asm])
        run([assembler,'-a64','-mbig','-mcell',asm,'-o',obj]); objects.append(obj)
    rows = list(samples())
    for variant in ('matching','wrong-last-expected','wrong-guard'):
        corrupt = variant == 'wrong-last-expected'
        bad_guard = variant == 'wrong-guard'
        directory = out/variant; directory.mkdir(exist_ok=True)
        words = [(*row[:3],row[3] ^ ((1<<63) if corrupt and i==len(rows)-1 else 0))
                 for i,row in enumerate(rows)]
        (directory/'vectors.inc').write_text(''.join('.quad '+','.join(map(hex,row))+'\n' for row in words))
        boot, elf = directory/'start.o', directory/'stack.elf'
        run([assembler,'-a64','-mbig','-mcell','--defsym',f'CASE_COUNT={len(rows)}',
             *(['--defsym','BAD_GUARD=1'] if bad_guard else []),'-I',directory,
             SRC/'start.S','-o',boot])
        run([linker,'-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000',
             '-T',SRC/'guest.ld','-o',elf,boot,*objects])
        expected = 250 if bad_guard else (len(rows) if corrupt else 0)
        raw = run([a.emulator.resolve(),'--elf',elf])
        if not re.fullmatch(r'stop=syscall pc=0x[0-9a-f]+ opcode=0x44000002 retired=\d+\n'
                            +f'ppu.r3={expected}\n',raw):
            raise RuntimeError(f'{variant}: unexpected emulator result\n{raw}')
        if a.qemu: run([a.qemu,'-cpu','970',elf],rc=expected)
        description = ('stack guard mismatch detected on first return' if bad_guard else
                       f'{len(rows)} nested C calls, r1 restored and both guard words intact')
        print(f'{variant}: {description}, result={expected}'+
              ('; agrees with QEMU PPC64/970' if a.qemu else ''))

    check_masks(out,assembler,linker,a.emulator.resolve(),a.qemu)

if __name__ == '__main__':
    main()
