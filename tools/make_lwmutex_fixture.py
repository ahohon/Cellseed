#!/usr/bin/env python3
"""Original plaintext guest initializes and tests a light mutex through a real FStub."""
import argparse
from pathlib import Path
import struct
from make_runtime_import_fixture import image as runtime_image

CREATE=0x2f85c0ef
FAILURES=('none','invalid-attributes','invalid-address','reserved-policy','wrong-module','unimplemented-trylock')

def image(mode='none',descriptor=False):
    if mode not in FAILURES: raise ValueError(mode)
    b=bytearray(runtime_image(descriptor=descriptor))
    def put(off,fmt,*v): struct.pack_into('>'+fmt,b,off,*v)
    # Template exports a genuine PPC64 stub at +0x100, following FStub 0x23008,
    # and a second one at +0x200 following 0x23000 (a different library).
    put(0x1d8,'I',0xaeb78725 if mode=='unimplemented-trylock' else CREATE)
    put(0x1d0,'I',CREATE)
    attr=0x181a0
    policy=3 if mode=='reserved-policy' else 2
    recursive=0 if mode=='invalid-attributes' else 0x10
    put(0x9a0,'II8s',policy,recursive,b'A\0\xffBname')
    w=[];fails=[]
    def add(*x):w.extend(x)
    def imm(r,n):
        if 0<=n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16&65535),0x60000000|r<<21|r<<16|(n&65535))
    def load(r,base,offset):add(0x80000000|r<<21|base<<16|offset)
    def check_i(r,n):
        add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0) # cmpwi / bne
    def check_r(a,c,equal=True):
        add(0x7c000278|a<<21|8<<16|c<<11,0x2c280000);fails.append((len(w),equal));add(0) # xor; cmpdi r8,0
    def call(offset):add(0x48000001|((offset-4*len(w))&0x03fffffc))
    imm(1,0x23f00);imm(2,0x1357);imm(15,0x23040)
    imm(3,0x23ff0 if mode=='invalid-address' else 0x23040);imm(4,attr)
    imm(7,0x1234);add(0x90ef0014) # stw r7,20(r15), canary in padding
    call(0x200 if mode=='wrong-module' else 0x100)
    if mode=='invalid-attributes':
        imm(7,0x80010002);check_r(3,7);load(6,15,0);check_i(6,0)
    else:
        check_i(3,0)
        for offset,expected in ((0,-1),(4,0),(8,0x12),(12,0),(20,0x1234)):
            load(6,15,offset);check_i(6,expected)
        load(14,15,16);imm(3,0x23058);imm(4,attr);call(0x100);check_i(3,0)
        load(6,15,40);check_r(6,14,equal=False) # distinct adjacent objects have distinct queues
    check_i(2,0x1357)
    add(0x38600000,0x48000008)
    fail=len(w);add(0x38600009,0x39600003,0x44000002)
    for branch in fails:
        i,eq=branch if isinstance(branch,tuple) else (branch,True)
        w[i]=(0x40820000 if eq else 0x41820000)|((fail-i)*4)
    assert len(w)*4<=0x100
    put(0x800,f'{len(w)}I',*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('output',type=Path);p.add_argument('--mode',choices=FAILURES,default='none')
    p.add_argument('--elf-v1',action='store_true')
    a=p.parse_args();a.output.write_bytes(image(a.mode,a.elf_v1))
