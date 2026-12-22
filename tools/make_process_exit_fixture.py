#!/usr/bin/env python3
"""A real guest FStub exits; an unreachable instruction after it poisons a canary."""
import argparse
from pathlib import Path
import struct
from make_libc_import_fixture import image as template
EXIT=0xe6f2c1e7

def image(status=0,mode='success'):
    b=bytearray(template())
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(0x1d0,'IIII',EXIT,0x96328741 if mode=='second-hook' else 0x2c847572,0x2f85c0ef,EXIT)
    put(0x9e0,'II8s',1,0x10,b'END!ABCD');put(0xa00,'II',0x18240,0x1354)
    put(0xa40,'III',0x3860004d,0x39600003,0x44000002) # registered callback would force a distinct status
    w=[];fails=[]
    def add(*xs):w.extend(xs)
    def imm(r,n):
        n&=0xffffffff
        if n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def sc(n):imm(11,n);add(0x44000002)
    def call(i):add(0x48000001|((0x300+64*i-len(w)*4)&0x03fffffc))
    def ok():add(0x2c230000);fails.append(len(w));add(0)
    imm(1,0x23f00);imm(2,0x1354);imm(15,0x23010)
    imm(3,65536);imm(4,0x200);imm(5,0x23010);sc(348);ok()
    imm(3,0x23040);imm(4,0x181e0);call(2);ok()
    imm(3,0);imm(4,0x181e8);imm(5,4);imm(6,0x23018);sc(403);ok()
    if mode in ('first-hook','second-hook','null-hook'):
        imm(3,0 if mode=='null-hook' else 0x18200);call(1)
    imm(3,status);call(3 if mode=='wrong-lib' else 0)
    # No returning BLR is allowed. A mistakenly returning stub changes escrow and raw-exits 79.
    imm(7,0x7331);add(0x90ef0010);bad=len(w);imm(3,79);sc(3)
    for i in fails:w[i]=0x40820000|((bad-i)*4)
    assert len(w)*4<0x1e0;put(0x800,f'{len(w)}I',*w);return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--status',type=int,default=0)
    p.add_argument('--mode',choices=('success','first-hook','second-hook','null-hook','wrong-lib'),default='success')
    a=p.parse_args();a.output.write_bytes(image(a.status,a.mode))
