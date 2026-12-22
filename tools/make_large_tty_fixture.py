#!/usr/bin/env python3
"""Own direct-entry PPC64 fixture: exactly 16 MiB TTY, optionally overflow by 1."""
import argparse
from pathlib import Path
import struct

CAP=16*1024*1024
CHUNK=1024*1024

def image(mode='cap'):
    assert mode in ('cap','over-one')
    words=[];fails=[]
    def add(*ops):words.extend(ops)
    def imm(r,n):
        n&=0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(words));add(0)
    def same(a,b):add(0x7c000278|a<<21|10<<16|b<<11);eq(10,0)
    def syscall(n):imm(11,n);add(0x44000002)
    # The owned 1 MiB guest heap is zero-filled, except our initial word.
    imm(3,CHUNK);imm(4,0x400);imm(5,0x2000);syscall(348);eq(3,0)
    imm(14,0x2000);add(0x81ee0000) # lwz r15,0(r14)
    imm(16,0x4100);add(0x920f0000) # stw r16,0(r15)
    def write(n):
        imm(3,1);add(0x388f0000) # addi r4,r15,0 (source)
        imm(5,n);imm(6,0x2008);syscall(403);eq(3,0)
        add(0x822e0008);imm(18,n);same(17,18) # lwz r17,8(r14), compare actual written
    for _ in range(CAP//CHUNK):write(CHUNK)
    write(0)
    if mode=='over-one':write(1)
    imm(3,0);add(0x48000008)
    fail=len(words);imm(3,7);syscall(3)
    for i in fails:words[i]=0x40820000|((fail-i)*4)
    code=struct.pack('>'+str(len(words))+'I',*words);assert len(code)<0x1000
    ident=b'\x7fELF\x02\x02\x01'.ljust(16,b'\0')
    h=ident+struct.pack('>HHIQQQIHHHHHH',2,21,1,0x1000,64,0,2,64,56,2,0,0,0)
    h+=struct.pack('>IIQQQQQQ',1,5,0x100,0x1000,0x1000,len(code),len(code),0x100)
    h+=struct.pack('>IIQQQQQQ',1,6,0,0x2000,0x2000,0,0x20,0x100)
    return h.ljust(0x100,b'\0')+code

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('cap','over-one'),default='cap');a=p.parse_args();a.output.write_bytes(image(a.mode))
