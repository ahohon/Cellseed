#!/usr/bin/env python3
"""Owned explicit model probes; no original guest input or external data."""
import argparse, struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
MODES=('small-pair','small-split','small-clear-split','small-bad-tail','small-after-tail','small-bad-mask',
       'small-bad-scissor','small-bad-zmask','small-bad-alias','small-after-nop','small-raw-read',
       'full-pair','full-backend-refusal')
def image(mode):
    assert mode in MODES
    b=bytearray(base())
    struct.pack_into('>IIIII',b,0x1d0,0x15bae46b,0xa547adde,0xe315a0b2,0x21ac3697,0x21397818)
    w=[];fails=[];offset=0
    full=mode.startswith('full-')
    width,height,pitch,color,depth=(1280,720,5120,0x0f57afc0,0x0ee72f40) if full else (4,4,64,0x100,0x300)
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
    def descriptor():
        fmt=((height.bit_length()-1)<<24)|((width.bit_length()-1)<<16)|0x145
        d=color if mode=='small-bad-alias' else depth
        scissor=width-1 if mode=='small-bad-scissor' else width
        emit([0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
              0x180208,fmt,pitch,color,d,color,64,0x4022c,pitch,
              0x100280,64,64,color,color,0x40220,1,0x402b8,0,
              0x80200,width<<16,height<<16,0x41d88,0x1000|height,
              0x40324,0x01010101,0x40370,0,0x808c0,scissor<<16,height<<16,
              0x41d90,0x00fe0100,0x41d8c,0xffffff00])
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
    emit([0x41800,0x01000000])
    if mode=='small-split':publish()
    descriptor()
    if mode=='small-bad-zmask':emit([0x4032c,0x7f])
    emit([0x41d94,0x73 if mode=='small-bad-mask' else 0xf3,0x40100,0])
    if mode=='small-clear-split':publish()
    emit([0x41800,0x01000010])
    if mode in ('small-bad-tail','full-backend-refusal'):emit([0x41d6c,0xff0,0x41d70,0x10000])
    if full:assert offset==(55 if mode=='full-backend-refusal' else 51)*4
    publish()
    if mode=='small-after-tail':emit([0x41d6c,0xff0,0x41d70,0x10000]);publish()
    if mode=='small-after-nop':emit([0x40100,0]);publish()
    if mode=='small-raw-read':
        imm(22,color); add(0x66d6c000,0x83760000) # oris r22,r22,0xc000 (zero-extended EA); lwz r27,0(r22)
    imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,(mode,len(w)*4)
    struct.pack_into('>'+'I'*len(w),b,0x800,*w)
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='small-pair');a=p.parse_args();a.output.write_bytes(image(a.mode))
