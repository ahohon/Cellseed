#!/usr/bin/env python3
"""Build a PPC64 ELF using register compares and verify mfcr on Cellseed and QEMU."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run


def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True)
    words=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l']
    rows=[]
    for row in range(32):
        words += [f'li 3,{row+1}']; expected=0
        for field in range(8):
            # All 8 fields vary independently across rows; SO copied at each compare.
            val=((row+2*field+row//(field+1))%3)-1
            so=(row>>(field%5))&1
            expected=(expected<<4)|((8 if val<0 else 4 if val>0 else 2)|so)
            words += [f'lis 9,{(-32768 if so else 0)}','ori 9,9,85','clrldi 9,9,32','mtxer 9',
                      f'li 11,{val}',f'cmpdi cr{field},11,0']
        dst=(0,12,31)[row%3]
        words += [f'li {dst},-1',f'mfcr {dst}']
        for bit in range(32):words += [f'{"bf" if expected&(1<<(31-bit)) else "bt"} {bit},stop']
        words += ['mfxer 8','xor. 7,8,9','bne stop','ld 6,0(14)',f'xor. 7,6,{dst}',
                  'bne stop','addi 14,14,8']
        rows.append(expected)
    words+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'mfcr.s';obj=out/'mfcr.o';elf=out/'mfcr.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:vals[-1]^=1<<63
        asm.write_text('\n'.join(words+['.quad '+hex(e) for e in vals]+['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled MFCR full-register cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
