#!/usr/bin/env python3
"""Independent GNU as/QEMU check of logical compare register operands, BF, width and XER."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu,algebraic=False):
    out.mkdir(exist_ok=True,parents=True)
    words=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l']
    rows=[]
    for field in range(8):
        for wide in (False,True):
            for i,(a,b) in enumerate(((0xffffffffffffffff,1),(1,0x8000000000000000),
                                    (0x12345678,0x8000000012345678),(0x80000000,0x7fffffff))):
                for so in (0,1):
                    mask=(1<<(64 if wide else 32))-1
                    x=a&mask;y=b&mask
                    if algebraic:
                        width=(64 if wide else 32)
                        if x&(1<<(width-1)):x-=1<<width
                        if y&(1<<(width-1)):y-=1<<width
                    flags=(so<<31)|0x60000055
                    nibble=(8 if x<y else 4 if x>y else 2)|so
                    rows.append((a,b,flags))
                    # In half the rows use r0 as an ordinary source, not a constant 0.
                    lhs=4 if i%2 else 0
                    words += [f'li 3,{len(rows)}',f'ld {lhs},0(14)','ld 5,8(14)','ld 9,16(14)','mtxer 9',
                              f'cmp{"" if algebraic else "l"}{"d" if wide else "w"} cr{field},{lhs},5']
                    for bit in range(4):words.append(f'{"bf" if nibble&(8>>bit) else "bt"} {field*4+bit},stop')
                    words+=['mfxer 8','xor. 7,8,9','bne stop','addi 14,14,24']
    words+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'cmp.s';obj=out/'cmp.o';elf=out/'cmp.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:
            x,y,f=vals[-1];vals[-1]=(y,x,f)
        asm.write_text('\n'.join(words+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000',
             '-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled {"signed cmp" if algebraic else "cmpl"} cases, Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);p.add_argument('--signed',action='store_true');a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu,a.signed)
