#!/usr/bin/env python3
"""Our PPU ELF for a test-only bootstrap: r3 is an already-created user context.
All commands and PUT are written by guest stores. Two genuine PSL1GHT FStubs.
"""
import argparse
from pathlib import Path
import struct
from make_libc_import_fixture import image as base_image
MODES=('ref','no-publish','partial','bad-method','bad-batch','bad-put','large-put','reverse-put',
       'forge-get','forge-ref','unmapped','bad-output','control-alias','wrong-module','init','free','bad-sync')
def image(mode='ref',value=0x9a71cde0):
    assert mode in MODES
    b=bytearray(base_image())
    struct.pack_into('>I',b,0x140+16,0x101b0);struct.pack_into('>I',b,0x16c+16,0x101c0)
    struct.pack_into('>IIII',b,0x1d0,0xa547adde,0x21ac3697,0x15bae46b,0xa547adde)
    w=[];fails=[]
    def add(*x):w.extend(x)
    def imm(r,n):
        n &= 0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&0xffff))
    def addi(d,a,n):add(0x38000000|d<<21|a<<16|(n&65535))
    def load(d,a,o):add(0x80000000|d<<21|a<<16|(o&65535))
    def store(d,a,o):add(0x90000000|d<<21|a<<16|(o&65535))
    def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
    def same(a,b):add(0x7c000278|a<<21|9<<16|b<<11);eq(9,0)
    def call(i):add(0x48000001|((0x300+64*i-len(w)*4)&0x03fffffc))
    def checkword(r,a,x):load(8,r,a);imm(7,x);same(8,7)
    def offset():
        addi(4,17,0);call(1);eq(3,0);load(6,17,0)
    def publish(k):
        addi(3,15,k);store(3,14,8)
        add(0x7c0004ac if mode!='bad-sync' else 0x7c0004ad)
        offset();store(6,16,0)
    # Bootstrap provides r3 only; no fixture knows native or GPU memory addresses.
    addi(14,3,0);imm(1,0x23f00);imm(2,0x1354);imm(17,0x23040)
    call(3 if mode=='wrong-module' else 0);addi(16,3,0)
    load(15,14,0);load(8,14,8);same(8,15)
    add(0x3caf0001);addi(5,5,-4);load(8,14,4);same(8,5)  # end=begin+65536-4
    checkword(14,12,0);checkword(16,0,0);checkword(16,4,0);checkword(16,8,0xffffffff)
    # Mapped IO extends beyond the user command segment.
    add(0x3c6f000f);addi(3,3,32767);offset();imm(7,0x000f7fff);same(6,7)
    if mode=='unmapped':add(0x3c6f0010);offset()
    elif mode=='bad-output':addi(3,15,0);imm(4,0x23ffe);call(1)
    elif mode=='control-alias':addi(3,15,0);addi(4,16,4);call(1)
    elif mode=='init':call(2)
    elif mode=='free':addi(3,15,0);imm(11,349);add(0x44000002)
    elif mode.startswith('forge'):imm(8,0x188);store(8,16,4 if mode=='forge-get' else 8)
    else:
        imm(7,0x00041d94 if mode=='bad-method' else 0x00040050);store(7,15,0)
        imm(7,value);store(7,15,4)
        checkword(16,4,0);checkword(16,8,0xffffffff)
        if mode=='no-publish':pass
        elif mode=='partial':publish(4)
        elif mode=='bad-put':imm(8,6);store(8,16,0)
        elif mode=='large-put':imm(8,65536);store(8,16,0)
        elif mode=='bad-batch':
            imm(7,0x00041d94);store(7,15,8);publish(16)
        else:
            publish(8);checkword(16,4,8);checkword(16,8,value)
            if mode=='reverse-put':imm(7,4);store(7,16,0)
            else:
                imm(7,0);store(7,15,8);imm(7,0x00040050);store(7,15,12);imm(7,value^0xa5a5a5a5);store(7,15,16)
                publish(20);checkword(16,4,20);checkword(16,8,value^0xa5a5a5a5)
    eq(2,0x1354);add(0x38600000,0x48000008)
    fail=len(w);add(0x38600009,0x39600003,0x44000002)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    assert len(w)*4<0x300
    struct.pack_into('>'+str(len(w))+'I',b,0x800,*w)
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.add_argument('--mode',choices=MODES,default='ref');p.add_argument('--value',type=lambda x:int(x,0),default=0x9a71cde0)
    a=p.parse_args();a.output.write_bytes(image(a.mode,a.value))
