#!/usr/bin/env python3
"""PPC64/Cell srawi sign extension and carry, including immediate 0 and 31."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run
def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True);mask=(1<<64)-1
    code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    for sh in range(32):
        for rc in (False,True):
            for mode in (0,1):
                low=(0x80000000 | ((1<<sh)-1) if mode else (0x12345678 if sh%2 else 0xffffffff))
                v=low|(0x8765432100000000 if sh%2 else 0x1234567800000000)
                val=low-(1<<32) if low>>31 else low;d=1<<sh;result=val//d
                f=0xe0000055 if (sh+mode)%2 else 0x40000055;x=(f&~(1<<29))|((val<0 and val%d!=0)<<29)
                cr0=((8 if result<0 else 4 if result else 2) if rc else 2)|(f>>31)
                src=4 if sh%2 else 0;dst=src if mode else 5
                rows.append((v,result&mask,f,x));code+=[f'li 3,{len(rows)}',f'ld {src},0(14)','ld 9,16(14)','mtxer 9',
                    'li 11,0','cmpdi 11,0',f'srawi{"." if rc else ""} {dst},{src},{sh}']
                for bit in range(4):code += [f'{"bf" if cr0&(8>>bit) else "bt"} {bit},stop']
                code+=['mfxer 8','ld 9,24(14)','xor. 7,8,9','bne stop','ld 10,8(14)',f'xor. 7,10,{dst}','bne stop','addi 14,14,32']
    code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'srawi.s';obj=out/'srawi.o';elf=out/'srawi.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:v,r,f,x=vals[-1];vals[-1]=(v,r,f,x^(1<<29))
        asm.write_text('\n'.join(code+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled SRAWI cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
