#!/usr/bin/env python3
"""Original direct-entry ELF, one joinable worker, no PT_TLS."""
import argparse,struct
from pathlib import Path
from make_runtime_import_fixture import image as base_image
def image(mode='normal'):
    b=bytearray(base_image());prog=0x18000;data=0x23000
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(0x1d8,'I',0x24a1ea07)
    # Extend RX region for worker and maintain validated text section.
    put(64+3*56+32,'QQ',0x300,0x300)
    put(0x500+64+16,'QQQ',prog,0x800,0x300)
    put(64+56+32,'Q',0x60) # writable file data; stack remains BSS.
    put(0x320,'QQQII',0x1122334455667788,0x8877665544332211,0,prog+0x180,0x2468)
    b[0x340:0x348]=b'worker\0\0'
    # descriptor moved to 0x23038, name 0x23040
    w=[];fails=[]
    def add(*v):w.extend(v)
    def imm(r,n):
        if 0<=n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def eq(r,n):add(0x2c200000|r<<16|(n&65535));fails.append(len(w));add(0)
    def sc(n):imm(11,n);add(0x44000002)
    imm(1,0x23f00);imm(2,0x1357);imm(15,data)
    imm(3,data+0x20);imm(4,data+0x38 if mode!='bad-descriptor' else data+0x30)
    imm(5,0x42);imm(6,1500);imm(7,65536);imm(8,1 if mode!='detached' else 0);imm(9,data+0x40)
    add(0x48000001|((0x100-4*len(w))&0x03fffffc));eq(3,0)
    add(0xe86f0020);imm(4,data+0x28);sc(44);eq(3,0)
    add(0xe90f0028);eq(8,0x47);add(0xe90f0030);eq(8,0x2468);eq(2,0x1357)
    imm(3,0);add(0x48000008)
    fail=len(w);imm(3,7);sc(3)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    assert len(w)*4<=0x100
    put(0x800,f'{len(w)}I',*w)
    # Seven-argument import must preserve r9 (name); use r11 for the slot.
    put(0x900+4*4,"4I",0x3d600002,0x816b3008,0x818b0000,0x804b0004)
    # Worker receives r3 argument and r2 TOC from its own descriptor,
    # uses distinct guest stack, writes TOC to shared memory, runs enough
    # instructions that the main join must block, then real raw thread exit.
    w=[0xf821ffc1,0xf8610010,0xe8610010,0x38630005,0x3de00002,0x61ef3000,0xf84f0030,0x38210040]
    w += [0x60000000]*32
    w += [0x39600029,0x44000002] if mode!='worker-fault' else [0x00000000]
    put(0x980,f'{len(w)}I',*w)
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','bad-descriptor','detached','worker-fault'),default='normal');a=p.parse_args();a.output.write_bytes(image(a.mode))
