#!/usr/bin/env python3
"""Exercise video resolution, or bound inspection (not success) of the real GCM init ABI."""
import argparse
from pathlib import Path
import struct
from make_libc_import_fixture import image as base_image
RES=0xe558748d
INIT=0x15bae46b

def image(mode='resolution'):
    b=bytearray(base_image())
    b[0x1c0:0x1ce]=b'cellSysutil\0'.ljust(14,b'\0')
    struct.pack_into('>IIII',b,0x1d0,RES,INIT,0x887572d5,RES if mode=='bad-module' else INIT)
    w=[];fails=[]
    def add(*xs):w.extend(xs)
    def imm(r,n):
        n&=0xffffffff
        if n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def call(i):add(0x48000001|((0x300+64*i-len(w)*4)&0x03fffffc))
    def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
    def half(base,offset,n):
        add(0xa0000000|9<<21|base<<16|offset);eq(9,n)
    def sys(n):imm(11,n);add(0x44000002)
    imm(1,0x23f00);imm(2,0x1354);imm(15,0x23040)
    if mode.startswith('gcm'):
        imm(3,0x100000);imm(4,0x400);imm(5,0x23020);sys(348);eq(3,0)
        imm(3,0x23050);imm(7,0x4abc);add(0x90e30000)
        imm(9,0x23020);add(0x80c90000);imm(4,0x10000);imm(5,0x100000)
        if mode=='gcm-hole':add(0x38c60008)
        if mode=='gcm-output':imm(3,0x18000)
        call(1 if mode=='gcm-wrong-module' else 3)
    else:
        imm(7,0x7612);add(0xb0ef0000,0xb0ef0006)
        for tag,width,height in ((1,1920,1080),(2,1280,720),(4,720,480),(5,720,576),(10,1600,1080),
                                 (11,1440,1080),(12,1280,1080),(13,960,1080)):
            imm(3,0x81 if mode=='3d' else tag);imm(4,0x23ffe if mode=='partial' else 0x23042)
            call(3 if mode=='bad-module' else 0);eq(3,0)
            half(15,2,width);half(15,4,height)
        half(15,0,0x7612);half(15,6,0x7612)
        imm(3,0);imm(4,0x23042);call(0);imm(7,0x8002b222);add(0x7c683a78);eq(8,0)
        half(15,2,960);half(15,4,1080);eq(2,0x1354)
    add(0x38600000,0x48000008)
    failed=len(w);add(0x38600009,0x39600003,0x44000002)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x300
    struct.pack_into('>'+str(len(w))+'I',b,0x800,*w);return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.add_argument('--mode',choices=('resolution','3d','partial','bad-module','gcm','gcm-hole','gcm-output','gcm-wrong-module'),default='resolution')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
