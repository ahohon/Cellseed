#!/usr/bin/env python3
"""Check a guest PPU thread ID via a real PS3 FStub and a dirty output u64."""
import argparse
from pathlib import Path
import struct
from make_runtime_import_fixture import image as base_image
NID=0x350d454e

def image(mode='success',descriptor=False):
    b=bytearray(base_image(descriptor=descriptor));struct.pack_into('>I',b,0x1d8,NID);struct.pack_into('>I',b,0x1d0,NID)
    b[0x970:0x9ac]=bytes(b[0x900:0x93c]);struct.pack_into('>I',b,0x308,0x18170)
    w=[];fails=[]
    def add(*x):w.extend(x)
    def imm(r,n):
        if 0<=n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def check(r,n):add(0x2c200000|r<<16|(n&65535));fails.append(len(w));add(0)
    def call(offset=0x170):add(0x48000001|((offset-4*len(w))&0x03fffffc))
    def sc(n):imm(11,n);add(0x44000002)
    def store(reg,base,offset):add(0x90000000|reg<<21|base<<16|offset)
    def load(reg,base,offset):add(0x80000000|reg<<21|base<<16|offset)
    imm(1,0x23f00);imm(2,0x1354);imm(15,0x23020);imm(9,0x1234)
    for off in (4,8,12,16):store(9,15,off)
    imm(3,0x2302c if mode=='bad-pointer' else 0x23028)
    call(0x200 if mode=='wrong-module' else 0x170);check(3,0)
    for off,n in ((4,0x1234),(8,0),(12,1),(16,0x1234)):load(8,15,off);check(8,n)
    imm(3,9);sc(141);check(3,0)
    imm(3,65536);imm(4,0x200);imm(5,0x23020);sc(348);check(3,0)
    load(14,15,0);store(9,14,0);store(9,14,4);add(0x386e0000) # addi r3,r14,0
    call();check(3,0);load(8,14,0);check(8,0);load(8,14,4);check(8,1)
    add(0x386e0000);sc(349);check(3,0);check(2,0x1354)
    add(0x38600000,0x48000008)
    fail=len(w);add(0x38600009,0x39600003,0x44000002)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    assert len(w)*4<=0x170
    struct.pack_into('>'+str(len(w))+'I',b,0x800,*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.add_argument('--mode',choices=('success','bad-pointer','wrong-module'),default='success');p.add_argument('--elf-v1',action='store_true')
    a=p.parse_args();a.output.write_bytes(image(a.mode,a.elf_v1))
