#!/usr/bin/env python3
"""Compare original LWZX encodings on GNU/QEMU-970 and Cellseed using BE fixture bytes."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True)
    data=bytes((17+i*73)%256 for i in range(40));rows=[]
    code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l',
          'lis 15,expected@ha','addi 15,15,expected@l','lis 9,0x6000','ori 9,9,0x55','mtxer 9']
    for off in (0,1,2,3,4,7,8,15,20,28,32,36):
        for ra,rb in ((0,0),(0,5),(4,0),(4,5),(4,4)):
            if ra==rb and ra and off%2:continue
            for dest in dict.fromkeys((ra,rb,3)):
                if not ra:code += ['li 0,-1',f'addi {rb},14,{off}']
                elif ra==rb:code += [f'addi 4,14,{off}','srdi 4,4,1']
                else:code += ['mr 4,14',f'li {rb},{off}']
                rows.append(int.from_bytes(data[off:off+4],'big'))
                code += ['cmpdi 14,0','mfcr 8',f'lwzx {dest},{ra},{rb}','mfcr 7','mfxer 6',
                         'ld 10,0(15)',f'xor 12,{dest},10',f'li 3,{len(rows)}','xor. 7,7,8','bne stop',
                         'xor. 6,6,9','bne stop','cmpdi 12,0','bne stop','addi 15,15,8']
    code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3',
           'data:','.byte '+','.join(map(str,data)),'.p2align 3','expected:']
    asm=out/'lwzx.s';obj=out/'lwzx.o';elf=out/'lwzx.elf'
    for negative in (False,True):
        vals=rows[:]
        if negative:vals[-1]^=1<<41
        asm.write_text('\n'.join(code+['.quad '+hex(v) for v in vals]+['.section .note.GNU-stack,"",@progbits','']))
        run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
        run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
        want=len(vals) if negative else 0
        raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
        run([qemu,'-cpu','970',elf],rc=want)
        print(f'{len(vals)} assembled LWZX cases: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
