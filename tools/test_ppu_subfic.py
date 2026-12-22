#!/usr/bin/env python3
"""PPC64/Cell subfic: compare sign extension, 64-bit no-borrow and CR on QEMU."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run
def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True);mask=(1<<64)-1
    code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    for imm in (-32768,-64,-2,-1,0,1,63,32767):
        for i,a in enumerate((0,1,mask,mask-1,1<<63,(1<<63)-1,imm&mask,(imm+1)&mask)):
            for mode in range(2):
                src=(0,4)[i%2];dst=src if mode==0 else 5
                flags=(0xe0000055,0x40000033)[(i+mode)%2];result=(imm-a)&mask
                xf=(flags&~(1<<29))|((int((imm&mask)>=a))<<29)
                rows.append((a,result,flags,xf));code+=[f'li 3,{len(rows)}',f'ld {src},0(14)','ld 9,16(14)','mtxer 9',
                    'li 11,0','cmpdi 11,0','mfcr 8',f'subfic {dst},{src},{imm}','mfcr 7','xor. 7,7,8','bne stop',
                    'mfxer 8','ld 9,24(14)','xor. 7,8,9','bne stop','ld 10,8(14)',f'xor. 7,10,{dst}','bne stop','addi 14,14,32']
    code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'subfic.s';obj=out/'subfic.o';elf=out/'subfic.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:a,r,f,x=vals[-1];vals[-1]=(a,r,f,x^(1<<29))
        asm.write_text('\n'.join(code+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled SUBFIC cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
