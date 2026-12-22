#!/usr/bin/env python3
"""Original compact CELL_LV2 guest with real FStubs for first-segment GCM."""
import argparse
import struct
from pathlib import Path
from make_libc_import_fixture import image as base_image


def image(mode="normal"):
    b=bytearray(base_image())
    wrapper=bytes(b[0xb00:0xb3c])
    b.extend(bytes(0x1400-len(b)))
    def put(off,fmt,*args): struct.pack_into(">"+fmt,b,off,*args)
    ph=0x1200
    b[ph:ph+4*56]=b[64:64+4*56];put(32,"Q",ph);put(56,"H",5)
    put(ph+32,"QQ",0x240,0x240)
    put(ph+56+32,"QQ",0x48,0x1000)
    put(ph+2*56+32,"QQ",64,64)
    put(ph+3*56+32,"QQ",0x700,0x700)
    put(ph+4*56,"IIQQQQQQ",7,4,0x320,0x23020,0x23020,4,12,16)
    put(24,"Q",0x23030);put(0x330,"II",0x18000,0x1354);put(0x320,"I",0x55)
    put(0x140+6,"H",5);put(0x140+16,"III",0x101b0,0x101d0,0x23000)
    put(0x1d0,"IIIII",0x15bae46b,0xe315a0b2,0xa547adde,0x21ac3697,0x21397818)
    put(0x200,"16I",64,0x1b434cec,4,0x00400001 if mode!="old-sdk" else 0x00220000,
        0x10140,0x10140,0x10140,0x1016c,0x01010000,0,0,0,0,0,0,0)
    for i in range(5):
        off=0xd00+64*i;b[off:off+len(wrapper)]=wrapper
        put(off+5*4,"I",0x81293000+i*4);put(0x300+i*4,"I",0x18500+i*64)
    w=[];fails=[]
    def add(*xs):w.extend(xs)
    def imm(r,n):
        n&=0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def addi(d,a,n):add(0x38000000|d<<21|a<<16|(n&65535))
    def lwz(d,a,o):add(0x80000000|d<<21|a<<16|(o&65535))
    def stw(d,a,o):add(0x90000000|d<<21|a<<16|(o&65535))
    def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
    def same(a,b):add(0x7c000278|a<<21|10<<16|b<<11);eq(10,0)
    def word(a,o,n):lwz(16,a,o);imm(17,n);same(16,17)
    def call(i):add(0x48000001|((0x500+64*i-len(w)*4)&0x03fffffc))
    def sys(n):imm(11,n);add(0x44000002)
    imm(14,0x23040)
    if mode=="preinit":call(2)
    imm(3,0x100000);imm(4,0x200 if mode=="wrong-pages" else 0x400);addi(5,14,0);sys(348);eq(3,0)
    lwz(15,14,0);imm(18,0x1122);stw(18,14,4)
    def init():
        addi(3,14,4)
        if mode=="bad-output":imm(3,0x18000)
        if mode=="io-output":addi(3,15,0)
        imm(4,0x1234 if mode=="bad-size" else 0x10000);imm(5,0x100000);addi(6,15,0)
        call(0);eq(3,0)
    init()
    if mode=="repeat":init()
    lwz(19,14,4);imm(17,0x60000000);same(19,17)
    lwz(20,19,0);addi(17,15,0x1000);same(20,17)
    lwz(16,19,4);addi(17,15,0x7ffc);same(16,17)
    lwz(16,19,8);same(16,20)
    # Configuration is the 24-byte CELL_GCM export layout; r3 is not assumed to be a status.
    addi(3,14,16)
    if mode=="bad-config":imm(3,0x23ff0)
    call(1);addi(17,14,16);same(3,17)
    word(14,16,0xc0000000);lwz(16,14,20);same(16,15)
    word(14,24,0x0f900000);word(14,28,0x100000)
    word(14,32,650000000);word(14,36,500000000)
    # Convert actual mapped IO and local addresses, including their first and last bytes.
    addi(3,15,0);addi(4,14,40);call(3);eq(3,0);word(14,40,0)
    addi(3,15,0x123);addi(4,14,40);call(3);eq(3,0);word(14,40,0x123)
    lwz(3,14,16);addi(4,14,40);call(3);eq(3,0);word(14,40,0)
    lwz(3,14,16);add(0x3c630f90);addi(3,3,-1);addi(4,14,40);call(3);eq(3,0);word(14,40,0x0f8fffff)
    imm(18,0x7788);stw(18,14,40)
    imm(3,0x23040);addi(4,14,40);call(3);imm(17,0x802100ff);same(3,17);word(14,40,0x7788)
    call(2);addi(22,3,0);imm(17,0x60100040);same(22,17)
    word(22,0,0x1000);word(22,4,0x1000);word(22,8,0xffffffff)
    if mode=="callback":
        lwz(9,19,12);lwz(12,9,0);lwz(2,9,4);add(0x7d8903a6,0x4e800421)
    if mode=="flip":call(4)
    imm(18,0x00040050 if mode!="bad-packet" else 0x00041d94);stw(18,20,0)
    imm(18,0xdeadbeef);stw(18,20,4)
    if mode!="over-current":
        addi(16,20,8);stw(16,19,8)
    if mode=="over-segment":
        addi(16,15,0x7fff);stw(16,19,8)
    add(0x7c0004ac);imm(18,0x1008);stw(18,22,0)
    word(22,4,0x1008);word(22,8,0xdeadbeef)
    eq(2,0x1354)
    imm(3,0);add(0x48000008)
    fail=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    assert len(w)*4<0x500,len(w)*4
    put(0x800,"I"*len(w),*w)
    return bytes(b)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
    p.add_argument("--mode",choices=("normal","preinit","wrong-pages","bad-size","bad-output","io-output","old-sdk","repeat","bad-config","callback","flip","bad-packet","over-current","over-segment"),default="normal")
    a=p.parse_args();a.output.write_bytes(image(a.mode))
