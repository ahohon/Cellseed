#!/usr/bin/env python3
"""Owned CPU-generated FIFO clear diagnostic; never an original capture."""
import argparse
import struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base

MODES=('good','bad-tail','bad-color','bad-stencil','bad-depth','bad-scissor','alpha-only','draw-tail','overlap','overrun','bad-format','prior-commit')

def image(mode):
    assert mode in MODES
    b=bytearray(base())
    struct.pack_into('>IIIII',b,0x1d0,0x15bae46b,0xa547adde,0xe315a0b2,0x21ac3697,0x21397818)
    w=[];fails=[];offset=0
    def add(*a):w.extend(a)
    def imm(r,n):
        n&=0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
    def call(i):add(0x48000001|((0x500+i*64-len(w)*4)&0x03fffffc))
    def args(*args):
        for r,n in enumerate(args,3):imm(r,n)
    def sys(n):imm(11,n);add(0x44000002)
    def emit(values):
        nonlocal offset
        for value in values:
            imm(18,value);add(0x92500000|offset);offset+=4
    def publish():
        add(0x3a300000|offset,0x922f0008,0x7c0004ac)
        imm(18,0x1000+offset);add(0x92550000)
    def fill(at,seed,count):
        add(0x3af60000|at);imm(18,seed);imm(24,count)
        loop=len(w)
        add(0x92570000,0x3af70004,0x3b18ffff,0x2c180000)
        add(0x40820000|(((loop-len(w))*4)&0xfffc))
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
    imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
    # Full pitched color and Z/S storage, including invisible padding.
    fill(0x100,0xa5123456,1536);fill(0x1a00,0x9abcdef0,1536);fill(0x3300,0xdeadbeef,16)
    imm(18,0x10293847)
    for at in (0x0fc,0x1900,0x19fc,0x3200,0x32fc,0x3340):add(0x92560000|at)
    color=0xf8fffc0 if mode=='overrun' else 0x100
    depth=0x200 if mode=='overlap' else 0x1a00
    fmt=0x05050144 if mode=='bad-format' else 0x05050145
    emit([0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
          0x180208,fmt,192,color,depth,0x3300,64,0x4022c,192,
          0x100280,64,64,0x3300,0x3300,0x40220,1,0x402b8,0,
          0x80200,0x00200000,0x00200000,0x41d88,0x1020])
    # The first full-surface clear, plus a second inner 16x16 clear. The
    # high color byte intentionally differs from old X in both commands.
    emit([0x40324,0x01010101,0x40370,0,0x808c0,0x00200000,0x00200000,
          0x40a70,1,0x4032c,0xff,0x41d90,0xab1d3557,0x41d8c,0xffffff00,
          0x41d94,0xf3,0x40100,0,0x40050,0x11223344])
    if mode=='prior-commit':
        publish();add(0x82750004);eq(19,0x1000+offset)
    sx=0x00100018 if mode=='bad-scissor' else 0x00100008
    emit([0x808c0,sx,0x00100008,0x41d90,0xcdf2b134,0x41d8c,0x12345678])
    if mode=='bad-color':emit([0x40324,0x01000000])
    if mode=='bad-stencil':emit([0x4032c,0x0f])
    if mode=='bad-depth':emit([0x40a70,0])
    emit([0x41d94,0x80 if mode=='alpha-only' else 0xf3,0x40100,0,0x40050,0x55667788])
    if mode in ('bad-tail','prior-commit'):emit([0x41d78,0x10])
    if mode=='draw-tail':emit([0x41808,5])
    publish();imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,(mode,len(w)*4)
    struct.pack_into('>'+'I'*len(w),b,0x800,*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='good');a=p.parse_args();a.output.write_bytes(image(a.mode))
