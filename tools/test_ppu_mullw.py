#!/usr/bin/env python3
"""GNU-assembled PPC64/Cell mullw, validate the full doubleword signed 32x32 product."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run
def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True);mask=(1<<32)-1
    code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    def signed(x):return ((x&mask)^(1<<31))-(1<<31)
    for a in (0,1,0x7fffffff,0xffffffff,0x80000000,0xbbbb0000abcdef01,0x300):
        for j,b in enumerate((0,2,0x7fffffff,0x80000000,0xffffffff,0xaaaaffff00000009,0x100000)):
            for mode in (0,1):
                src=0 if j%2 else 4;rb=5;dst=src if mode else rb
                want=signed(a)*signed(b)&((1<<64)-1);rows.append((a,b,want))
                code+=[f'li 3,{len(rows)}',f'ld {src},0(14)','ld 5,8(14)','li 9,85','mtxer 9','li 11,0',
                       'cmpdi 11,0','mfcr 8',f'mullw {dst},{src},{rb}','mfcr 7','xor. 7,7,8','bne stop',
                       'mfxer 8','xor. 7,8,9','bne stop','ld 10,16(14)',
                       f'xor. 7,{dst},10','bne stop','addi 14,14,24']
    code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'mullw.s';obj=out/'mullw.o';elf=out/'mullw.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:v,b,r=vals[-1];vals[-1]=(v,b,r^(1<<45))
        asm.write_text('\n'.join(code+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled MULLW full-result cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
