#!/usr/bin/env python3
"""Original guest code: copy into high heap, overlap move, scan, copy back, free."""
import argparse
from pathlib import Path
import struct
from make_runtime_import_fixture import image as runtime_image


def image(failure="none"):
    b=bytearray(runtime_image())
    # One physical ELF image, with both module records and named file-backed tables.
    # Preserve the already tested original implementation of the PSL1GHT stub ABI.
    wrapper=bytes(b[0x900:0x93c])
    b.extend(bytes(0xd00-len(b)))
    def put(off,fmt,*v): struct.pack_into('>'+fmt,b,off,*v)
    prog=0x18000
    put(64+3*56+32,'QQ',0x400,0x400)
    put(0x500+64+32,'Q',0x400)
    put(64+56+32,'Q',16)
    for i in [4,5]: put(0x500+i*64+32,'Q',16)
    put(0x140+6,'H',3)
    put(0x140+16,'III',0x101c0,0x101d0,0x23000)
    put(0x16c+16,'III',0x101b0,0x101dc,0x2300c)
    put(0x1d0,'IIII',0x6bf66ea7,0x27427742,0x2d36462b,0xdc09357e)
    for i in range(4):
        ofs=0xb00+i*64
        b[ofs:ofs+len(wrapper)]=wrapper
        put(ofs+5*4,'I',0x81293000+i*4)
        put(0x300+i*4,'I',prog+0x300+i*64)
    b[0x9e0:0x9e6]=b'ABCD\0Z'
    w=[];fails=[]
    def add(*v): w.extend(v)
    def imm(r,n):
        if 0<=n<=32767: add(0x38000000|r<<21|n)
        else: add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def addi(rt,ra,n): add(0x38000000|rt<<21|ra<<16|(n&65535))
    def expect(r,n):
        add(0x2c200000|r<<16|(n&65535));fails.append(len(w));add(0)
    def xor_check(a,c):
        add(0x7c000278|a<<21|8<<16|c<<11);expect(8,0)
    def call(i): add(0x48000001|((0x300+64*i-len(w)*4)&0x03fffffc))
    def sys(n): imm(11,n);add(0x44000002)
    imm(1,0x23f00);imm(2,0x1357);imm(16,0x23010)
    imm(3,65536);imm(4,0x200);addi(5,16,0);sys(348);expect(3,0)
    add(0x81d00000) # lwz r14,0(r16): guest VA returned by sysMemoryAllocate
    addi(3,14,0);imm(4,0x181e0);imm(5,6);call(0);xor_check(3,14)
    addi(3,14,0);call(2);expect(3,4)
    addi(15,14,1);addi(3,15,0);addi(4,14,0);imm(5,5);call(1);xor_check(3,15)
    addi(3,14,0);call(2);expect(3,5) # right overlap: AABCD\0
    add(0x812e0000);imm(7,0x41414243);xor_check(9,7)
    addi(3,14,0);addi(4,15,0);imm(5,5);call(1);xor_check(3,14)
    addi(3,14,0);call(2);expect(3,4) # left overlap: ABCD\0
    addi(3,16,8);addi(4,14,0);imm(5,5);call(0)
    add(0x81230000);imm(7,0x41424344);xor_check(9,7)
    addi(3,14,0);addi(4,14,0);imm(5,0);call(1);xor_check(3,14)
    if failure=="overlap":
        addi(3,15,0);addi(4,14,0);imm(5,4);call(0)
    elif failure=="no-nul":
        imm(3,0x23fff);imm(4,65);add(0x98830000);call(2)
    elif failure=="unknown": call(3)
    addi(3,14,0);sys(349);expect(3,0)
    if failure=="stale":
        addi(3,16,8);addi(4,14,0);imm(5,4);call(0)
    expect(2,0x1357)
    add(0x38600000,0x48000008)
    fail=len(w);add(0x38600009,0x39600003,0x44000002)
    for i in fails: w[i]=0x40820000|((fail-i)*4)
    assert len(w)*4 < 0x1e0
    put(0x800,f'{len(w)}I',*w)
    return bytes(b)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('output',type=Path)
    p.add_argument('--failure',choices=['none','overlap','no-nul','stale','unknown'],default='none')
    a=p.parse_args();a.output.write_bytes(image(a.failure))
