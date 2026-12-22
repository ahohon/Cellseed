#!/usr/bin/env python3
"""Build original rldimi/alias tests with GNU as, execute the identical ELF in QEMU and Cellseed."""
import argparse
from pathlib import Path
from test_ppu_compiler import MASK, SRC, run

def check(out,emulator,assembler,linker,qemu):
    out.mkdir(exist_ok=True,parents=True)
    ops=[('rldimi',f',{sh},{mb}',sh,mb) for sh,mb in
         [(0,0),(0,32),(0,63),(1,32),(1,63),(8,48),(16,32),(31,31),(31,32),(32,31),
          (32,32),(33,33),(47,60),(63,0),(63,63)]]
    ops += [('insrdi',',8,7',49,7)]
    cases=[]
    body=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l']
    for mnemonic,suffix,sh,mb in ops:
        for i,v in enumerate((0,0x8000000000000001,MASK,0xd18ed607f305a2c9)):
            for rc in (False,True):
                # Oracle assembles from source bits, not CPU's host rotate+mask expression.
                target=4 if i%2 else 5
                dest=v if target==4 else v^0xf05003aaaaaa551f
                oldbits=f'{dest:064b}';srcbits=f'{v:064b}';rot=srcbits[sh:]+srcbits[:sh]
                bits=list(oldbits);j=mb
                while True:
                    bits[j]=rot[j]
                    if j==63-sh:break
                    j=(j+1)%64
                result=int(''.join(bits),2)
                xe=0xe0000055 if i%2 else 0x60000055
                cases.append((v,result,xe,dest))
                nibble=(8 if result>>63 else 4 if result else 2) if rc else 2
                nibble|=xe>>31
                body += [f'li 3,{len(cases)}','ld 4,0(14)','ld 5,24(14)','ld 9,16(14)','mtxer 9','li 11,0','cmpdi 11,0',
                         f'{mnemonic}{"." if rc else ""} {target},4{suffix}']
                for bit in range(4):body += [f'{"bf" if nibble&(8>>bit) else "bt"} {bit},stop']
                body += ['mfxer 8','xor. 7,8,9','bne stop','ld 6,8(14)',f'xor. 7,{target},6','bne stop','addi 14,14,32']
    body += ['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
    asm=out/'rldimi.s';obj=out/'rldimi.o';elf=out/'rldimi.elf'
    for negative in (False,True):
        rows=[(v,e^((1<<63) if negative and j+1==len(cases) else 0),x,d) for j,(v,e,x,d) in enumerate(cases)]
        asm.write_text('\n'.join(body+['.quad '+','.join(map(hex,row)) for row in rows]+
                                 ['.section .note.GNU-stack,"",@progbits','']))
        run([assembler,'-a64','-mbig','-mcell',asm,'-o',obj])
        run([linker,'-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000',
             '-T',SRC/'guest.ld','-o',elf,obj])
        want=len(cases) if negative else 0
        raw=run([emulator,'--elf',elf])
        if 'stop=syscall ' not in raw or not raw.endswith(f'\nppu.r3={want}\n'):raise RuntimeError(raw)
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(cases)} rldimi/alias/CR0/XER GNU-as cases: Cellseed and QEMU agree, return {want}.')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    check(a.out,a.emulator.resolve(),a.cross_prefix+'as',a.cross_prefix+'ld',a.qemu)
