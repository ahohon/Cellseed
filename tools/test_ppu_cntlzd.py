#!/usr/bin/env python3
"""GNU-assembled PPC64/Cell CNTLZD across all 65 possible observed counts."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True)
    words=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    for n in range(65):
        for rc in (False,True):
            v=0 if n==64 else (1<<(63-n))|(0xaef7128300000081&((1<<(63-n))-1));so=n%2
            d=4 if n%2 else 0;src=4 if n%3 else 0
            x=0x60000055|(so<<31);field=((4 if n else 2) if rc else 8)|so
            rows.append((v,n,x));words+=[f'li 3,{len(rows)}',f'ld {src},0(14)','ld 9,16(14)','mtxer 9',
                                         'li 11,-1','cmpdi 11,0',f'cntlzd{"." if rc else ""} {d},{src}']
            for bit in range(4):words += [f'{"bf" if field&(8>>bit) else "bt"} {bit},stop']
            words+=['mfxer 8','xor. 7,8,9','bne stop','ld 10,8(14)',f'xor. 7,10,{d}','bne stop','addi 14,14,24']
    words+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'count.s';obj=out/'count.o';elf=out/'count.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:v,n,x=vals[-1];vals[-1]=(v,n^64,x)
        asm.write_text('\n'.join(words+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled CNTLZD cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
