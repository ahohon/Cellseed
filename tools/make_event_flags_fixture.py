#!/usr/bin/env python3
"""Own direct-entry PPC64 raw event flag state fixture; no threads or scheduler."""
import argparse
from pathlib import Path
import struct

def image(mode='normal'):
    assert mode in ('normal','wait','shared','bad-create')
    w=[];fails=[]
    def add(*ops):w.extend(ops)
    def imm(r,n):
        n&=0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
    def same(a,b):add(0x7c000278|a<<21|10<<16|b<<11);eq(10,0)
    def syscall(n):imm(11,n);add(0x44000002)
    def expect(code):imm(18,code);same(3,18)
    def create(out,attr,initial=5):imm(3,out);imm(4,attr);imm(5,initial);syscall(82)
    def event(n,b=0):add(0x38740000);imm(4,b);syscall(n) # addi r3,r20,0
    def get(expected):event(139,0x2048);eq(3,0);add(0xea2e0048);imm(18,expected);same(17,18) # ld r17,72(r14)
    imm(14,0x2000);create(0x2040,0x2000)
    if mode=='bad-create':expect(0x80010002)
    else:
        eq(3,0);add(0x828e0040) # lwz r20,64(r14), actual ID
        if mode=='wait':event(85,1)
        get(5);event(87,10);eq(3,0);get(15);event(118,12);eq(3,0);get(12)
        event(83);eq(3,0);event(139,0x2048);expect(0x80010005);add(0xea2e0048);eq(17,0)
        event(83);expect(0x80010005)
    imm(3,0);add(0x48000008)
    failure=len(w);imm(3,7);syscall(3)
    for i in fails:w[i]=0x40820000|((failure-i)*4)
    code=struct.pack('>'+str(len(w))+'I',*w);assert len(code)<0x500
    attr=struct.pack('>IIQIIQ',2,0x100 if mode=='shared' else 0x200,0,0,0x20000,0x70696e6e65640000)
    if mode=='bad-create':attr=bytes(32)
    data=attr.ljust(0x40,b'\0')+struct.pack('>IIQ',0xdeadbeef,0x12345678,0xabcdef0123456789)
    ident=b'\x7fELF\x02\x02\x01'.ljust(16,b'\0')
    h=ident+struct.pack('>HHIQQQIHHHHHH',2,21,1,0x1000,64,0,2,64,56,2,0,0,0)
    h+=struct.pack('>IIQQQQQQ',1,5,0x100,0x1000,0x1000,len(code),len(code),0x100)
    h+=struct.pack('>IIQQQQQQ',1,6,0x600,0x2000,0x2000,len(data),0x100,0x100)
    return (h.ljust(0x100,b'\0')+code).ljust(0x600,b'\0')+data
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','wait','shared','bad-create'),default='normal');a=p.parse_args();a.output.write_bytes(image(a.mode))
