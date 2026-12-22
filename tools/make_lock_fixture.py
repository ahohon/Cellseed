#!/usr/bin/env python3
"""Original guest exercises create/lock/unlock through separate real FStubs."""
import argparse
from pathlib import Path
import struct
from make_libc_import_fixture import image as template

def image(recursive=True,mode='ok'):
    b=bytearray(template())
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(0x1d0,'IIII',0x2f85c0ef,0x1573dc3f,0x1bc200f4,0x1573dc3f)
    put(0x9e0,'II8s',2,0x10 if recursive else 0x20,b'ONE PPU!')
    w=[];fails=[]
    def add(*x):w.extend(x)
    def imm(r,n):
        if 0<=n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def check_i(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
    def rc(n):
        if not n:check_i(3,0);return
        imm(7,n);add(0x7c000278|3<<21|8<<16|7<<11);check_i(8,0)
    def call(i):
        imm(3,0x23040);add(0x48000001|((0x300+i*64-len(w)*4)&0x03fffffc))
    def expect(offset,n):add(0x80000000|9<<21|15<<16|offset);check_i(9,n)
    imm(1,0x23f00);imm(2,0x1357);imm(15,0x23040);imm(4,0x181e0)
    call(0);rc(0);expect(0,-1)
    if mode=='waiters':
        imm(7,1);add(0x90ef0004) # stw r7,4(r15)
    imm(4,521);call(3 if mode=='wrong-module' else 1);rc(0);expect(0,1);expect(12,0)
    imm(4,0);call(1);rc(0 if recursive else 0x80010008);expect(12,1 if recursive else 0)
    if recursive:call(2);rc(0);expect(0,1);expect(12,0)
    call(2);rc(0);expect(0,-1);call(2);rc(0x80010009);expect(0,-1)
    check_i(2,0x1357)
    add(0x38600000,0x48000008)
    fail=len(w);add(0x38600009,0x39600003,0x44000002)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    assert len(w)*4<0x1e0
    put(0x800,f'{len(w)}I',*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.add_argument('--nonrecursive',action='store_true');p.add_argument('--mode',choices=('ok','waiters','wrong-module'),default='ok')
    a=p.parse_args();a.output.write_bytes(image(not a.nonrecursive,a.mode))
