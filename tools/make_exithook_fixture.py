#!/usr/bin/env python3
"""Build a guest that really registers two exitspawn callbacks, but never spawns."""
import argparse
from pathlib import Path
import struct
from make_libc_import_fixture import image as template

def image(mode='success'):
    b=bytearray(template())
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(0x1d0,'IIII',0x2c847572,0x96328741,0xa2c7ba64,0x2c847572)
    put(0x9e0,'IIII',0x18200,0x1234,0x18220,0)
    # These are genuine compact descriptors; if either callback ever ran
    # immediately, the guest would exit with 77/78 instead of succeeding.
    for off,status in ((0xa00,77),(0xa20,78)):
        put(off,'III',0x38600000|status,0x39600003,0x44000002)
    w=[];fails=[]
    def add(*x):w.extend(x)
    def imm(r,n):
        if 0<=n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def call(i,a):imm(3,a);add(0x48000001|((0x300+i*64-len(w)*4)&0x03fffffc))
    imm(1,0x23f00);imm(2,0x1354)
    call(0,0) # empty registration: neither reserves the first slot nor invokes anything
    if mode=='desc-fault':call(0,0x23ffc)
    if mode=='entry-fault':put(0x9e0,'I',0x23020)
    if mode=='bad-toc':put(0x9e4,'I',5)
    call(3 if mode=='wrong-lib' else 0,0x181e0)
    call(0,0x181e8) # stored entry is not overwritten
    call(1,0x181e8);call(1,0xffffffff) # ignored when occupied, not dereferenced
    if mode=='spawn':call(2,0)
    add(0x2c020000|0x1354);fails.append(len(w));add(0)
    add(0x38600000,0x48000008)
    fail=len(w);add(0x38600009,0x39600003,0x44000002)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    put(0x800,f'{len(w)}I',*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.add_argument('--mode',choices=('success','desc-fault','entry-fault','bad-toc','wrong-lib','spawn'),default='success')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
