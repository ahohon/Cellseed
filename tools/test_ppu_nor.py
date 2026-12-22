#!/usr/bin/env python3
"""GNU-assembled PPC64/Cell 64-bit NOR including NOT aliases, RC, all CR0 bits, XER."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True);mask=(1<<64)-1
    code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    for a,b in ((0,0),(mask,0),(mask,mask),(0x8000000000000000,1),(0xffffffff,0),(1,0xdeadbeef13579bdf),
                (0x1234567887654321,0x1122334455667788),(0x80000000,0x7fffffff)):
        for mode,(src,dst,rb) in enumerate(((0,0,6),(4,6,6),(4,5,7),(0,5,0))):
            for rc in (False,True):
                for so in (0,1):
                    rhs=a if src==rb else b
                    val=(~a & ~rhs) & mask;x=0x60000055|(so<<31)
                    field=(8 if val>>63 else 4 if val else 2) if rc else 2;field|=so
                    rows.append((a,b,val,x));code+=[f'li 3,{len(rows)}',f'ld {src},0(14)']
                    if src!=rb:code+=[f'ld {rb},8(14)']
                    code+=['ld 9,24(14)','mtxer 9','li 11,0','cmpdi 11,0']
                    op='not' if mode==3 else 'nor'
                    code+=[f'{op}{"." if rc else ""} {dst},{src}'+('' if mode==3 else f',{rb}')]
                    for bit in range(4):code += [f'{"bf" if field&(8>>bit) else "bt"} {bit},stop']
                    code+=['mfxer 8','xor. 7,8,9','bne stop','ld 10,16(14)',f'xor. 7,10,{dst}','bne stop','addi 14,14,32']
    code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'nor.s';obj=out/'nor.o';elf=out/'nor.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:a,b,v,x=vals[-1];vals[-1]=(a,b,v^(1<<63),x)
        asm.write_text('\n'.join(code+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled NOR/NOT cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
