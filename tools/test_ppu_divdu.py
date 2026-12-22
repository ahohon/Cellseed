#!/usr/bin/env python3
"""Check all four DIVDU forms. On zero divisors only compare ISA-defined state."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True);mask=(1<<64)-1
    code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    operands=((0,0),(7,0),(mask,0),(0,1),(1,1),(7,2),(mask,1),(1<<63,1),(mask,3),
              ((1<<63)-1,1<<63),(1<<63,1<<63),((1<<63)+13,1<<63),(mask,mask),
              (0x1234567887654321,0x100000001),(0x7fffffffffffffff,0x100000000),
              (mask,10),(0xffffffff,0x100000000),(mask,0x102030405))
    for j,(a,b) in enumerate(operands):
        for oe in (False,True):
            for rc in (False,True):
                for flags in (0x60000055,0xa0000037):
                    mnemonic='divdu'+('o' if oe else '')+('.' if rc else '')
                    left=(0,4)[j%2];right=5;dest=(left,right,3)[j%3]
                    expected_xer=(flags&~(1<<30) if b else flags|0xc0000000) if oe else flags
                    old_cr=int(f'{2|(flags>>31):x}'*8,16);expected_cr=old_cr;cr_mask=0xffffffff
                    quo=a//b if b else 0
                    if rc:
                        cmp=8 if quo&(1<<63) else (4 if quo else 2)
                        expected_cr=(old_cr&0x0fffffff)|((cmp|(expected_xer>>31))<<28)
                        if not b:cr_mask=0x1fffffff # keep only defined CR0.SO and CR1..7
                    rows.append((a,b,quo,flags,expected_xer,expected_cr,cr_mask))
                    code += [f'ld {left},0(14)','ld 5,8(14)','ld 9,24(14)','mtxer 9','li 11,0']
                    for f in range(8):code += [f'cmpdi cr{f},11,0']
                    code += [f'{mnemonic} {dest},{left},{right}','mfcr 7','mfxer 6',
                             'ld 10,16(14)',f'xor 12,{dest},10',f'li 3,{len(rows)}',
                             'ld 9,32(14)','xor. 6,6,9','bne stop','ld 9,40(14)','xor 7,7,9',
                             'ld 9,48(14)','and. 7,7,9','bne stop']
                    if b:code+=['cmpdi 12,0','bne stop'] # Never assign an oracle to undefined RT
                    code+=['addi 14,14,56']
    code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'divdu.s';obj=out/'divdu.o';elf=out/'divdu.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:
            altered=list(vals[-1]);assert altered[1];altered[2]^=1<<41;vals[-1]=tuple(altered)
        asm.write_text('\n'.join(code+['.quad '+','.join(map(hex,v)) for v in vals]+['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled DIVDU cases (excluding undefined fields): Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
