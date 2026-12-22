#!/usr/bin/env python3
"""PPC64/Cell neg/nego[.] versus QEMU: full GPR, CR0, XER incl. sticky SO."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True);mask=(1<<64)-1
    body=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    for oe in (False,True):
        for rc in (False,True):
            for i,v in enumerate((0,1,mask-1,mask,(1<<63)-1,1<<63,(1<<63)+1,0x80000000)):
                for f in (0x20000055,0x60000055,0xa0000055,0xe0000055):
                    w=(-v)&mask;x=f
                    if oe:
                        x&=0xbfffffff
                        if v==1<<63:x|=0xc0000000
                    cr0=(((8 if w>>63 else 4 if w else 2)|(x>>31)) if rc else (2|(f>>31)))
                    rows.append((v,w,f,x));src,dst=((0,0),(4,5),(5,0))[i%3]
                    body += [f'li 3,{len(rows)}',f'ld {src},0(14)','ld 9,16(14)','mtxer 9','li 11,0','cmpdi 11,0',
                             f'neg{"o" if oe else ""}{"." if rc else ""} {dst},{src}']
                    for bit in range(4):body += [f'{"bf" if cr0&(8>>bit) else "bt"} {bit},stop']
                    body += ['mfxer 8','ld 9,24(14)','xor. 7,8,9','bne stop','ld 6,8(14)',f'xor. 7,6,{dst}',
                             'bne stop','addi 14,14,32']
    body+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'neg.s';obj=out/'neg.o';elf=out/'neg.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:
            v,w,f,x=vals[-1];vals[-1]=(v,w^(1<<63),f,x)
        asm.write_text('\n'.join(body+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled NEG cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
