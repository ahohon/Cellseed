#!/usr/bin/env python3
"""A guest program exercises real create/destroy/lock FStubs and checks all repairs."""
import argparse
from pathlib import Path
import struct
from make_libc_import_fixture import image as base_image
CREATE,DESTROY,LOCK=0x2f85c0ef,0xc3476d0c,0x1573dc3f

def image(mode='success'):
    b=bytearray(base_image())
    struct.pack_into('>IIII',b,0x1d0,CREATE,DESTROY,LOCK,DESTROY)
    struct.pack_into('>II8s',b,0x9e0,1,0x10,b'DESTROY ')
    w=[];fails=[]
    def add(*xs):w.extend(xs)
    def imm(r,n):
        if 0<=n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def check(r,n,eq=True):
        add(0x2c000000|r<<16|(n&65535));fails.append((len(w),eq));add(0)
    def compare(a,c,eq=True):
        add(0x7c000278|a<<21|8<<16|c<<11);check(8,0,eq)
    def rc(n=0):
        if n:imm(7,n);compare(3,7)
        else:check(3,0)
    def load(r,offset):add(0x80000000|r<<21|15<<16|offset)
    def store(r,offset):add(0x90000000|r<<21|15<<16|offset)
    def call(i,dst=0x23040):
        imm(3,dst);add(0x48000001|((0x300+64*i-len(w)*4)&0x03fffffc))
    imm(1,0x23f00);imm(2,0x1354);imm(15,0x23040);imm(4,0x181e0)
    imm(7,0x4321);store(7,20);call(0);rc();load(14,16)
    if mode=='bad-id':imm(7,0x95001234);store(7,16)
    call(3 if mode=='wrong-module' else 1,0x23ff0 if mode=='bad-ptr' else 0x23040);rc()
    load(9,0);check(9,-2);load(9,8);check(9,0x11);load(9,16);compare(9,14);load(9,20);check(9,0x4321)
    call(1);rc(0x80010002);imm(4,0x181e0);call(0);rc()
    load(9,16);compare(9,14,False);load(9,0);check(9,-1)
    imm(4,0);call(2);rc();call(2);rc();call(1);rc(0x8001000a)
    load(9,0);check(9,1);load(9,12);check(9,1);check(2,0x1354)
    add(0x38600000,0x48000008)
    failed=len(w);add(0x38600009,0x39600003,0x44000002)
    for i,eq in fails:w[i]=(0x40820000 if eq else 0x41820000)|((failed-i)*4)
    assert len(w)*4<0x1e0
    struct.pack_into('>'+str(len(w))+'I',b,0x800,*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.add_argument('--mode',choices=('success','bad-id','bad-ptr','wrong-module'),default='success')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
