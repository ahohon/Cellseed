#!/usr/bin/env python3
"""Plaintext self-checking raw LV2 PPC ELF for the opt-in idle context model."""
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
    def move(d,a): add(0x38000000|d<<21|a<<16)
    def eq(r,n):
        add(0x2c000000|r<<16|(n&65535))
        failures.append(len(words));add(0)
    def same(a,b):
        add(0x7c000278|a<<21|10<<16|b<<11);eq(10,0)
    def word(addr,off,value):
        lwz(16,addr,off);imm(17,value);same(16,17)
    def call(n): imm(11,n);add(0x44000002)
    imm(14,0x2000)
    # Reserve local VRAM by real raw syscall; map context separately.
    imm(3,0x2000);imm(4,0x2008);imm(5,0x100000);imm(6,8);imm(7,0x300000);imm(8,16);imm(9,8);call(668);eq(3,0)
    lwz(20,14,0)
    imm(3,0x2010);imm(4,0x2018);imm(5,0x2020);imm(6,0x2028);move(7,20);imm(8,0x200);call(670);eq(3,0)
    lwz(21,14,16);ld(22,14,24);ld(23,14,32);ld(24,14,40)
    word(14,24,0);word(14,32,0);word(14,40,0)
    word(22,0x40,0);word(22,0x44,0);word(22,0x48,0)
    word(23,8,0x100000);word(23,0x2c,0x1000);word(23,0x34,0x1400);word(23,0x50,0x200)
    word(24,0,0x1337c0d3);word(24,0x1000,0xffffffff);word(24,0x1004,0xffffffff)
    word(24,0x1400,0xffffffff);word(24,0x1408,0);word(24,0x140c,0xffffffff)
    # The actual PPU event queue id comes from driver info. Verify no events
    # were fabricated and no event-array bytes were modified.
    lwz(25,23,0x12d0);imm(16,0x1122);stw(16,14,0x80);stw(16,14,0x60)
    move(3,25);imm(4,0x2080);imm(5,1);imm(6,0x2060);call(131);eq(3,0)
    word(14,0x60,0);word(14,0x80,0x1122)
    if mode=="publish":imm(16,4);stw(16,22,0x40)
    if mode=="early-free":move(3,20);call(669)
    if mode=="wait":imm(3,1);call(141)
    move(3,21);call(671);eq(3,0)
    if mode=="stale":lwz(16,22,0x40)
    move(3,20);call(669);eq(3,0)
    imm(3,0);add(0x48000008)
    fail=len(words);imm(3,9);call(3)
    for i in failures:words[i]=0x40820000|((fail-i)*4)
    code=struct.pack(f">{len(words)}I",*words)
    ident=b"\x7fELF\x02\x02\x01".ljust(16,b"\0")
    header=ident+struct.pack(">HHIQQQIHHHHHH",2,21,1,0x1000,64,0,2,64,56,2,0,0,0)
    load=struct.pack(">IIQQQQQQ",1,5,0x100,0x1000,0x1000,len(code),len(code),0x100)
    load+=struct.pack(">IIQQQQQQ",1,6,0,0x2000,0x2000,0,256,8)
    return (header+load).ljust(0x100,b"\0")+code


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path);p.add_argument("--mode",choices=("normal","publish","early-free","wait","stale"),default="normal")
    a=p.parse_args();a.output.write_bytes(image(a.mode))
