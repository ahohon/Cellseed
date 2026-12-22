#!/usr/bin/env python3
"""Independent PPC64 big-endian ELF/QEMU STWX differential, no external guest images."""
import argparse
import random
import struct
import subprocess
import tempfile
from pathlib import Path

BASE=0x20000
MASK=(1<<64)-1
P64=lambda *v:struct.pack('>'+('Q'*len(v)),*v)
P32=lambda *v:struct.pack('>'+('I'*len(v)),*v)
def xform(rs,ra,rb):return 31<<26|rs<<21|ra<<16|rb<<11|151<<1
def ld(r,a,off):return 58<<26|r<<21|a<<16|off
def std(r,a,off):return 62<<26|r<<21|a<<16|off
def addi(r,a,n):return 14<<26|r<<21|a<<16|(n&0xffff)
def addis(r,a,n):return 15<<26|r<<21|a<<16|(n&0xffff)
def spr(r,num,write=False):return 31<<26|r<<21|(num&31)<<16|(num>>5)<<11|(467 if write else 339)<<1

def fixture(opcode,regs,flags,memory):
    # Independently generate an ELF64/MSB machine-21 ELFv2 executable.
    # GPR31 is the known record anchor; all other GPRs loaded from data.
    code=[addis(31,0,BASE>>16),ld(29,31,256),31<<26|29<<21|255<<12|144<<1,
          ld(29,31,264),spr(29,1,True),ld(29,31,272),spr(29,8,True),ld(29,31,280),spr(29,9,True)]
    code += [ld(reg,31,reg*8) for reg in range(31)]
    code += [opcode]
    code += [std(reg,31,384+reg*8) for reg in range(32)]
    for instruction,off in [(31<<26|29<<21|19<<1,640),(spr(29,1),648),(spr(29,8),656),(spr(29,9),664)]:
        code.extend([instruction,std(29,31,off)])
    # Linux PPC64 syscall write, then exit; AFTER full snapshot.
    code += [addi(0,0,4),addi(3,0,1),addi(4,31,320),addi(5,0,352),0x44000002,
             addi(0,0,1),addi(3,0,0),0x44000002]
    program=P32(*code)
    data=P64(*regs,*flags)+bytes(32)+memory+bytes(288)
    header=struct.pack('>16sHHIQQQIHHHHHH',b'\x7fELF\x02\x02\x01'+bytes(9),2,21,1,0x10100,64,0,2,64,56,2,0,0,0)
    ph1=struct.pack('>IIQQQQQQ',1,5,0,0x10000,0x10000,0x100+len(program),0x100+len(program),0x1000)
    ph2=struct.pack('>IIQQQQQQ',1,6,0x1000,BASE,BASE,len(data),len(data),0x1000)
    image=header+ph1+ph2
    image=image.ljust(0x100,b'\0')+program
    return image.ljust(0x1000,b'\0')+data

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('qemu',type=Path);parser.add_argument('driver',type=Path)
    args=parser.parse_args();qemu=args.qemu.resolve(strict=True);driver=args.driver.resolve(strict=True)
    rng=random.Random(0x53545758)
    control=(0x9e37ac6d,0xe000007f,0x1122334455667788,0x8877665544332211)
    shapes=[(3,4,5),(3,3,5),(5,3,5),(0,0,7),(0,5,0),(7,0,7),(7,7,7),(31,4,5),(7,31,5),(7,5,31),(0,0,0),(30,30,30)]
    cases=[]
    for rs,ra,rb in shapes:
        for index in range(12):
            regs=[rng.getrandbits(64) for _ in range(32)];regs[31]=BASE
            target=BASE+320+index*3
            if ra and ra==rb:target &= ~1
            if ra==0:regs[rb]=target
            elif ra==rb:regs[ra]=target//2 | (1<<63)
            elif ra==31:regs[rb]=target-BASE
            elif rb==31:regs[ra]=target-BASE
            else:
                regs[ra]=rng.getrandbits(64);regs[rb]=(target-regs[ra])&MASK
            if regs[31]!=BASE:raise ValueError('record register invalid')
            flags=control if index%2 else (0x1234fedc,0x80000000,control[2],control[3])
            memory=bytes(rng.getrandbits(8) for _ in range(64));opcode=xform(rs,ra,rb)
            want=bytearray(memory);offset=target-(BASE+320)
            want[offset:offset+4]=P32(regs[rs]&0xffffffff)
            expected=bytes(want)+P64(*regs,*flags)
            cases.append((opcode,regs,flags,memory,expected))
    wire=P32(len(cases))+b''.join(P32(op)+P64(*regs,*flags)+mem for op,regs,flags,mem,_ in cases)
    r=subprocess.run([driver],input=wire,capture_output=True,timeout=60)
    if r.returncode or r.stderr or len(r.stdout)!=352*len(cases):
        raise ValueError(f'Cellseed driver failed: {r.stderr}')
    with tempfile.TemporaryDirectory() as folder:
        path=Path(folder)/'owned-stwx.elf'
        for i,(op,regs,flags,mem,expected) in enumerate(cases):
            path.write_bytes(fixture(op,regs,flags,mem));path.chmod(0o700)
            r2=subprocess.run([qemu,path],capture_output=True,timeout=10)
            ours=r.stdout[i*352:(i+1)*352]
            if r2.returncode or r2.stderr or r2.stdout!=expected or ours!=expected:
                offset=next((k for k,(a,b) in enumerate(zip(r2.stdout,expected)) if a!=b),None)
                raise ValueError(f'case {i}: QEMU rc={r2.returncode}; stderr={r2.stderr}; byte mismatch={offset}; Cellseed exact={ours==expected}')
    print(f'{len(cases)}/{len(cases)} QEMU PPC64 differential: all 64 backing bytes, 32 GPRs, CR/XER/LR/CTR; source/address aliasing and aligned/unaligned wrap cases; exact independent oracle')
if __name__=='__main__':main()
