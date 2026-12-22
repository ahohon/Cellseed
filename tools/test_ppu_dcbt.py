#!/usr/bin/env python3
"""GNU-assembled user-mode DCBT TH=0 with mapped/unmapped/unaligned addresses."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True);mask=(1<<64)-1
    code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l',
          'lis 15,sentinel@ha','addi 15,15,sentinel@l','li 9,85','mtxer 9'];rows=[]
    for src,b in [(0,3),(4,5),(5,5),(0,0)]:
        for i,val in enumerate((0,1,7,0xdead0000,mask,1<<63,128,240)):
            # Use r0/r3 carefully: r3 is the status at stop so do not pass it as an address.
            rb=6 if b==3 else b
            a=0 if src==0 else (i&1)
            rows.append((a,val));code+=['ld 4,0(14)',f'ld {rb},8(14)','li 11,0','cmpdi 11,0','mfcr 8',
                'ld 10,0(15)',f'dcbt {src},{rb}', 'dcbt 0,15','mfcr 7',f'li 3,{len(rows)}',
                'xor. 7,7,8','bne stop','mfxer 8','xor. 7,8,9','bne stop','ld 11,0(15)','xor. 7,11,10',
                'bne stop','addi 14,14,16']
    code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'touch.s';obj=out/'touch.o';elf=out/'touch.elf'
    for negative in (False,True):
        body=code[:]
        if negative:
            # Positive hardware checks for every row; only corrupt the saved sentinel on the final row.
            last=max(i for i,s in enumerate(body) if s=='ld 11,0(15)');body.insert(last,'xori 10,10,1')
        asm.write_text('\n'.join(body+['.quad '+','.join(map(hex,v)) for v in rows]+
                                ['.p2align 7','sentinel: .quad 0x1122334455667788','.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(rows) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(rows)} assembled DCBT address pairs: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
