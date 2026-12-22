#!/usr/bin/env python3
"""Hand-assembled plaintext PPC64 ELF using raw LV2 resource syscalls 675/668/669."""
import argparse
import struct
from pathlib import Path


def image(mode="normal"):
    words, failures = [], []
    def add(*ops): words.extend(ops)
    def imm(r,n):
        n &= 0xffffffff
        if n<32768: add(0x38000000|r<<21|n)
        else: add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def lwz(d,a,o): add(0x80000000|d<<21|a<<16|(o&65535))
    def ld(d,a,o): add(0xe8000000|d<<21|a<<16|(o&65532))
    def stw(d,a,o): add(0x90000000|d<<21|a<<16|(o&65535))
    def std(d,a,o): add(0xf8000000|d<<21|a<<16|(o&65532))
    def move(d,a): add(0x38000000|d<<21|a<<16)
    def eq(r,n):
        add(0x2c000000|r<<16|(n&65535))
        failures.append(len(words));add(0)
    def same(a,b):
        add(0x7c000278|a<<21|10<<16|b<<11)
        eq(10,0)
    def call(n): imm(11,n);add(0x44000002)
    # Map twice. An otherwise-unused output remains unchanged.
    imm(14,0x2000);imm(18,0x8899);std(18,14,8)
    move(3,14);imm(4,0x2008);imm(5,8);call(675);eq(3,0)
    lwz(16,14,0);eq(16,0);ld(15,14,0);ld(16,14,8);same(16,18)
    imm(17,0x60000000);same(15,17)
    imm(18,0x7654);stw(18,15,0)
    imm(3,0x2010);imm(4,0);imm(5,8);call(675);eq(3,0)
    lwz(16,14,16);eq(16,0);ld(16,14,16);same(16,15);lwz(16,15,0);same(16,18)
    def alloc(size=0x100000):
        imm(3,0x2018);imm(4,0x2020);imm(5,size);imm(6,8);imm(7,0x300000);imm(8,16);imm(9,8)
        call(668);eq(3,0)
    alloc();lwz(21,14,24);ld(20,14,32)
    # Check lower BE address word using a word comparison (base has bit31 set),
    # and check the upper word is separately zero.
    lwz(16,14,32);eq(16,0)
    lwz(16,14,36);imm(17,0xc0000000);same(16,17)
    lwz(16,20,0);eq(16,0)
    imm(18,0x3456);stw(18,20,0);lwz(16,20,0);same(16,18)
    add(0x3e940010) # addis r20,r20,16: end + 1 MiB
    imm(18,0x5678);stw(18,20,-4);lwz(16,20,-4);same(16,18)
    if mode=="oob": lwz(16,20,0)
    move(3,21);call(669);eq(3,0)
    if mode=="stale": lwz(16,20,-4)
    if mode=="double-free":move(3,21);call(669)
    alloc();ld(22,14,32);lwz(16,22,0);eq(16,0)
    lwz(3,14,24);call(669);eq(3,0)
    imm(3,0);add(0x48000008)
    fail=len(words);imm(3,9);call(3)
    for i in failures:words[i]=0x40820000|((fail-i)*4)
    code=struct.pack(f">{len(words)}I",*words)
    ident=b"\x7fELF\x02\x02\x01".ljust(16,b"\0")
    header=ident+struct.pack(">HHIQQQIHHHHHH",2,21,1,0x1000,64,0,2,64,56,2,0,0,0)
    load=struct.pack(">IIQQQQQQ",1,5,0x100,0x1000,0x1000,len(code),len(code),0x100)
    load+=struct.pack(">IIQQQQQQ",1,6,0,0x2000,0x2000,0,64,8)
    return (header+load).ljust(0x100,b"\0")+code


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path);p.add_argument("--mode",choices=("normal","oob","stale","double-free"),default="normal")
    a=p.parse_args();a.output.write_bytes(image(a.mode))
