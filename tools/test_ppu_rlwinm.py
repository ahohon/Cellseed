#!/usr/bin/env python3
"""GNU-assembled PPC64 ELF: check all 64 result bits and CR0/XER in Cellseed + QEMU."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True)
    ops=[('rlwinm',f',{sh},{mb},{me}',sh,mb,me) for sh,mb,me in
        ((0,0,31),(0,31,0),(0,1,0),(0,31,30),(1,0,0),(31,31,31),
         (12,20,31),(7,3,7),(28,12,4),(30,17,16),(15,18,8),(3,6,6))]
    ops+=[('srwi',',20',12,20,31),('slwi',',7',7,0,24),('rotlwi',',3',3,0,31),('clrlwi',',4',0,4,31)]
    rows=[];body=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l']
    for name,args,sh,mb,me in ops:
        for i,v in enumerate((0xfffffffe00000000,0x1234567880000001,0xff00ff00ffffffff,0x900000012e7dc801)):
            for rc in (False,True):
                # Oracle operates on an explicit sequence of 64 bits, in ISA order.
                bits=f'{v&0xffffffff:032b}';rot=bits[sh:]+bits[:sh];dup=rot+rot
                enabled=[False]*64;idx=32+mb
                while True:
                    enabled[idx]=True
                    if idx==32+me:break
                    idx=(idx+1)%64
                e=int(''.join(bit if keep else '0' for bit,keep in zip(dup,enabled)),2)
                x=0x60000055|(i%2<<31);rows.append((v,e,x))
                nibble=((8 if e>>63 else 4 if e else 2) if rc else 2)|(x>>31)
                dest=4 if i%2 else 5
                body += [f'li 3,{len(rows)}','ld 4,0(14)','ld 9,16(14)','mtxer 9','li 11,0','cmpdi 11,0',
                         f'{name}{"." if rc else ""} {dest},4{args}']
                for bit in range(4):body += [f'{"bf" if nibble&(8>>bit) else "bt"} {bit},stop']
                body += ['mfxer 8','xor. 7,9,8','bne stop','ld 6,8(14)',f'xor. 7,6,{dest}','bne stop','addi 14,14,24']
    body+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'word.s';obj=out/'word.o';elf=out/'word.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:
            x,y,z=vals[-1];vals[-1]=(x,y^(1<<47),z)
        asm.write_text('\n'.join(body+['.quad '+','.join(map(hex,row)) for row in vals]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled rlwinm/alias GPR64/CR/XER cases: Cellseed and QEMU/970 return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
