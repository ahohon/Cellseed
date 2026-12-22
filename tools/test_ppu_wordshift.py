#!/usr/bin/env python3
"""Independent GNU/QEMU-970 differential test for both PPC64 word register shifts."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True)
    code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    for op in ('slw','srw'):
        for rc in (False,True):
            for j,n in enumerate((0,1,8,30,31,32,33,63,64,65,95,96,0xabcd00001234007f)):
                for flag in (0x60000055,0xe000007f):
                    a=(0xffffeeee80000001,0x11119999deadbeef,0xffffffff00000000)[j%3]
                    low=a%(1<<32); b=n%64
                    want=(low*(2**b)%(1<<32)) if op=='slw' else (low//(2**b))
                    rows.append((a,n,want,flag));src=0 if j%2 else 4;rb=5;dst=(src,rb,3)[j%3]
                    # r3 holds the final test index; if also destination we save it after the tested instruction.
                    code += [f'ld {src},0(14)','ld 5,8(14)','ld 10,16(14)','ld 9,24(14)','mtxer 9',
                             'cmpdi 10,0','mfcr 8','li 11,-1','cmpdi 11,0']
                    if not rc:code+=['mfcr 8']
                    code += [f"{op}{'.' if rc else ''} {dst},{src},{rb}",'mfcr 7','mfxer 6',
                             f'xor 12,{dst},10',f'li 3,{len(rows)}','xor. 7,7,8','bne stop',
                             'xor. 6,6,9','bne stop','cmpdi 12,0','bne stop','addi 14,14,32']
    code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'wordshift.s';obj=out/'wordshift.o';elf=out/'wordshift.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:v,b,r,f=vals[-1];vals[-1]=(v,b,r^(1<<45),f)
        asm.write_text('\n'.join(code+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled SLW/SRW full-state cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
