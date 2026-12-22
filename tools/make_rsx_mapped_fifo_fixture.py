#!/usr/bin/env python3
"""Self-checking raw LV2 PPC ELF: live IO mapping, raw FIFO reset and SET_REF."""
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
    imm(3,0x2000);imm(4,0x2008);imm(5,0x100000);imm(6,8);imm(7,0x300000);imm(8,16);imm(9,8);call(668);eq(3,0)
    lwz(20,14,0)
    imm(3,0x2010);imm(4,0x2018);imm(5,0x2020);imm(6,0x2028);move(7,20);imm(8,0x200);call(670);eq(3,0)
    lwz(21,14,16);ld(22,14,24)
    def allocate(out,dst):
        imm(3,0x100000);imm(4,0x400);imm(5,out);call(348);eq(3,0);lwz(dst,14,out-0x2000)
    allocate(0x2030,23);allocate(0x2034,24)
    def iomap(io,ea):
        move(3,21);imm(4,io);move(5,ea);imm(6,0x100000);imm(7,0);call(672);eq(3,0)
    iomap(0x600000,24)
    if mode!="hole":iomap(0x700000,23)
    if mode=="alias":iomap(0x800000,24)
    # reset raw FIFO to the final command header word of the first IO page.
    move(3,21);imm(4,1);imm(5,0x6ffffc);imm(6,0x6ffffc);imm(7,0);imm(8,0);call(674);eq(3,0)
    word(22,0x40,0x6ffffc);word(22,0x44,0x6ffffc);word(22,0x48,0)
    # Write a SET_REF command cross-page; the parameter is in another EA.
    add(0x3f380010) # addis r25,r24,16 -> end of page
    imm(18,0x00040050);stw(18,25,-4)
    imm(18,0xaabbccdd);stw(18,23,0)
    # No execution yet; even the already-written header alone isn't published.
    word(22,0x44,0x6ffffc);word(22,0x48,0)
    add(0x7c0004ac) # sync
    imm(18,0x700004);stw(18,22,0x40)
    word(22,0x44,0x700004);word(22,0x48,0xaabbccdd)
    # Next batch combines a NOP and a second SET_REF.
    imm(18,0);stw(18,23,4);imm(18,0x00040050);stw(18,23,8)
    imm(18,0x12345678);stw(18,23,12)
    if mode=="bad-batch":imm(18,0x00041d94);stw(18,23,16)
    word(22,0x48,0xaabbccdd)
    add(0x7c0004ac);imm(18,0x700014 if mode=="bad-batch" else 0x700010);stw(18,22,0x40)
    word(22,0x44,0x700010);word(22,0x48,0x12345678)
    if mode=="pinned":move(3,23);call(349)
    move(3,21);imm(4,0x600000);imm(5,0x200000);call(673);eq(3,0)
    if mode=="unmapped":imm(18,0x700014);stw(18,22,0x40)
    move(3,23);call(349);eq(3,0);move(3,24);call(349);eq(3,0)
    move(3,21);call(671);eq(3,0);move(3,20);call(669);eq(3,0)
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
    p.add_argument("output",type=Path);p.add_argument("--mode",choices=("normal","hole","alias","bad-batch","pinned","unmapped"),default="normal")
    a=p.parse_args();a.output.write_bytes(image(a.mode))
