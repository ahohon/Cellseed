#!/usr/bin/env python3
"""GNU-assembled PPC64/Cell MTOCRF, independently check each field on QEMU/970."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True)
    words=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[]
    for field in range(8):
        for digit in range(16):
            src=(0,12)[digit%2];so=(field+digit)%2
            # Set every other field too, so selecting the wrong field is observable.
            words += [f'lis 9,{(-32768 if so else 0)}','ori 9,9,85','clrldi 9,9,32','mtxer 9','li 11,0']
            for f in range(8):words += [f'cmpdi cr{f},11,0']
            nibbles=[2|so]*8;nibbles[field]=digit
            expected=int(''.join(f'{d:x}' for d in nibbles),16)
            shift=4*(7-field);val=0x1234567800000000|(0xfaced00d&~(15<<shift))|(digit<<shift)
            rows.append((val,expected));words += [f'li 3,{len(rows)}',f'ld {src},0(14)',f'mtocrf {0x80>>field},{src}',
                'mfcr 8','ld 6,8(14)','xor. 7,8,6','bne stop','mfxer 8','xor. 7,8,9','bne stop','addi 14,14,16']
    words+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'one.s';obj=out/'one.o';elf=out/'one.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:v,e=vals[-1];vals[-1]=(v,e^0x1000)
        asm.write_text('\n'.join(words+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled MTOCRF register checks: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
