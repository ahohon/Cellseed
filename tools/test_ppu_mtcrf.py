#!/usr/bin/env python3
"""Check all FXM masks for the classic L=0 encoding separately from MTOCRF."""
import argparse
from pathlib import Path
from test_ppu_compiler import SRC,run

def verify(out,emulator,tools,qemu):
    out.mkdir(exist_ok=True,parents=True)
    for half in (0,128):
        code=['.abiversion 2','.text','.globl _start','_start:','lis 14,data@ha','addi 14,14,data@l'];rows=[];enc=[]
        for fxm in range(half,half+128):
            src=(0,12)[fxm%2];so=fxm%2;value=0xdeadbeef7654ba98^((fxm*0x01100101)&0xffffffff)
            # Initialize entire CR via individual cmpdi instructions (no MTCRF dependency).
            code += ['ld 9,16(14)','mtxer 9','li 11,0']
            for f in range(8):code += [f'cmpdi cr{f},11,0']
            expected=int(''.join(f'{(value>>(28-4*f))&15:x}' if fxm&(128>>f) else f'{2|so:x}' for f in range(8)),16)
            rows.append((value,expected,(so<<31)|0x60000055))
            # GAS otherwise optimizes single-bit masks to MTOCRF under -mcell.
            # Assemble just this instruction with the classic PPC mnemonic table.
            code += [f'li 3,{len(rows)}',f'ld {src},0(14)','.machine push','.machine ppc',
                     f'mtcrf {fxm},{src}','.machine pop',
                     'mfcr 8','ld 6,8(14)','xor. 7,8,6','bne stop','mfxer 8',
                     'xor. 7,8,9','bne stop','addi 14,14,24']
            enc.append((31<<26)|(src<<21)|(fxm<<12)|(144<<1))
        code+=['li 3,0','stop:','li 0,1','sc','.section .rodata,"a",@progbits','.p2align 3','data:']
        asm=out/'mtcrf.s';obj=out/'mtcrf.o';elf=out/'mtcrf.elf';rawtext=out/'mtcrf-text.bin'
        for negative in (False,True):
            vals=rows[:]
            if negative:v,e,f=vals[-1];vals[-1]=(v,e^0x1000,f)
            asm.write_text('\n'.join(code+['.quad '+','.join(map(hex,v)) for v in vals]+['.section .note.GNU-stack,"",@progbits','']))
            run([tools+'as','-a64','-mbig','-mcell',asm,'-o',obj])
            run([tools+'objcopy','-O','binary','-j','.text',obj,rawtext])
            blob=rawtext.read_bytes();actual={int.from_bytes(blob[i:i+4],'big') for i in range(0,len(blob),4)}
            if not set(enc)<=actual: raise ValueError(f'assembler did not encode classic L=0 forms: {set(enc)-actual}')
            run([tools+'ld','-m','elf64ppc','-static','--build-id=none','-z','max-page-size=0x1000','-T',SRC/'guest.ld','-o',elf,obj])
            want=len(vals) if negative else 0
            raw=run([emulator,'--elf',elf]);assert 'stop=syscall ' in raw and raw.endswith(f'\nppu.r3={want}\n'),raw
            run([qemu,'-cpu','970',elf],rc=want)
            print(f'MTCRF FXM {half}..{half+127}: Cellseed and QEMU both return {want}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--emulator',type=Path,required=True);p.add_argument('--cross-prefix',required=True)
    p.add_argument('--qemu',required=True);a=p.parse_args()
    verify(a.out,a.emulator.resolve(),a.cross_prefix,a.qemu)
