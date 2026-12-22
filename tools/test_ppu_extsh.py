#!/usr/bin/env python3
"""GNU-assembled PPC64/Cell X-form EXTSB, EXTSH and EXTSW, compared on Cellseed and QEMU/970."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run


def verify(out,emulator,tools,qemu,word=False,byte=False):
    out.mkdir(exist_ok=True,parents=True)
    words=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l']
    rows=[]
    opcode='extsb' if byte else ('extsw' if word else 'extsh')
    bvalues=(0xfeedface0000ff00,0xffffffff0000fe01,0xdeadbeef5678ab7f,0x112233445566fe80,
             0xff,0xfedcba9876540fff,0xc0ffee00aad1237e,0xc00000000000fe81)
    wvalues=(0xfeedface00000000,0xffffffff00000001,0x012345677fffffff,0x0000000080000000,
             0xffffffff,0xcafedeadffffffff,0xfaceb00c7ffffffe,0x1234567880000001)
    hvalues=(0x123456789abc0000,0xffffffffffff0001,0xdeadbeef56787fff,0x1122334455668000,
             0xffff,0xfedcba987654ffff,0xc0ffee00aad17ffe,0xc000000000008001)
    for val in bvalues if byte else (wvalues if word else hvalues):
        for source,dest in ((0,0),(4,5),(5,0)):
            for rc in (False,True):
                for so in (0,1):
                    signed=int.from_bytes(val.to_bytes(8,'big')[-(1 if byte else 4 if word else 2):],'big',signed=True)
                    want=signed%(1<<64);flags=(so<<31)|0x60000055
                    # Initial CR0 is EQ, from cmpdi r11,0, with the selected SO.
                    cr0=(2 if not rc else 8 if signed<0 else 4 if signed>0 else 2)|so
                    rows.append((val,want,flags))
                    words += [f'li 3,{len(rows)}',f'ld {source},0(14)','ld 9,16(14)','mtxer 9',
                              'li 11,0','cmpdi 11,0',f'{opcode}{"." if rc else ""} {dest},{source}']
                    for bit in range(4):
                        words.append(f'{"bf" if cr0&(8>>bit) else "bt"} {bit},stop')
                    words += ['mfxer 8','xor. 7,8,9','bne stop','ld 6,8(14)',f'xor. 7,6,{dest}',
                              'bne stop','addi 14,14,24']
    words+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/(opcode+'.s');obj=out/(opcode+'.o');elf=out/(opcode+'.elf')
    for negative in (False,True):
        vals=rows[:]
        if negative:
            x,y,z=vals[-1];vals[-1]=(x,y^(1<<63),z)
        asm.write_text('\n'.join(words+['.quad '+','.join(map(hex,v)) for v in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000',
             '-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled {opcode.upper()} cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);m=p.add_mutually_exclusive_group()
    m.add_argument('--word',action='store_true');m.add_argument('--byte',action='store_true');a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu,a.word,a.byte)
