#!/usr/bin/env python3
"""Owned tiny XRGB descriptor/depth clear controls; never an original capture."""
import argparse
import struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base

MODES=('descriptor','depth','depth-masked','f3','f3-after-depth','f3-after-descriptor',
       'rgb-partial','alpha-only','bad-inactive-offset','bad-inactive-pitch','argb-disabled',
       'bad-format','bad-dma','overlap','bad-align','bad-extent','bad-color-mask',
       'bad-scissor','bad-clear-mask','bad-depth-mask','bad-tail','report-first')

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
    def fill(at,seed):
        # Guest stores the whole pitched 4x4 block, including every padding
        # word. All three blocks and their guard words are checked by observer.
        add(0x3af60000|at);imm(18,seed);imm(24,64)
        loop=len(w)
        add(0x92570000,0x3af70004,0x3b18ffff,0x2c180000)
        add(0x40820000|(((loop-len(w))*4)&0xfffc))
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
    imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
    fill(0x100,0x11223344);fill(0x300,0x55667788);fill(0x500,0xdeadbeef)
    imm(18,0x10293847)
    for at in (0x0fc,0x200,0x2fc,0x400,0x4fc,0x600):add(0x92560000|at)
    params={'format':0x02020145,'dma':0xfeed0000,'color':0x100,'depth':0x300,
            'inactive_b':0x100,'inactive_c':0x100,'inactive_d':0x100,'inactive_pitch':64}
    if mode=='bad-inactive-offset':params['inactive_c']=0
    if mode=='bad-inactive-pitch':params['inactive_pitch']=128
    if mode=='argb-disabled':params['format']=0x02020148
    if mode=='bad-format':params['format']=0x02020144
    if mode=='bad-dma':params['dma']=0xfeed0001
    if mode=='overlap':params['depth']=0x180
    if mode=='bad-align':params['color']=0x104
    if mode=='bad-extent':params['format']=0x03020145
    if mode=='report-first':emit([0x41800,0x01000000])
    # Source-level descriptor method order is known from the public SDK;
    # every address and extent here is owned synthetic, not guest-captured.
    emit([0x40194,params['dma'],0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
          0x180208,params['format'],64,params['color'],params['depth'],params['inactive_b'],params['inactive_pitch'],0x4022c,64,
          0x100280,64,64,params['inactive_c'],params['inactive_d'],0x40220,1,0x402b8,0,
          0x80200,0x00040000,0x00040000,0x41d88,0x1004])
    if mode in ('descriptor','f3-after-descriptor'):
        emit([0x40050,0x11223344]);publish()
        if mode=='descriptor':
            imm(3,0);add(0x48000008)
        else:
            # Commit a descriptor by itself, then observe second-batch
            # refusal without rolling back that earlier legitimate state.
            add(0x82750004);eq(19,0x1000+offset)
    if mode!='descriptor':
        color_mask=0x01000000 if mode=='bad-color-mask' else 0x01010101
        emit([0x40324,color_mask,0x40370,0,0x808c0,0x00040000,0x00040000,
              0x41d90,0x00fe0100,0x41d8c,0xffffff00])
        if mode=='depth-masked':emit([0x808c0,0x00020001,0x00020001,0x41d8c,0x89abcd5a,0x4032c,0xf])
        if mode=='rgb-partial':emit([0x41d90,0xa1b2c3d4])
        if mode=='bad-scissor':emit([0x408c0,0x00010008])
        if mode=='bad-depth-mask':emit([0x40a70,0])
        if mode=='f3-after-depth':emit([0x41d94,3])
        mask=3 if mode in ('depth','depth-masked','bad-tail','bad-depth-mask') else (0x30 if mode=='rgb-partial' else 0x80 if mode=='alpha-only' else 0xf4 if mode=='bad-clear-mask' else 0xf3)
        emit([0x41d94,mask,0x40100,0,0x40050,0x55667788])
        if mode=='bad-tail':emit([0x41808,5])
        publish()
        imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,(mode,len(w)*4)
    struct.pack_into('>'+'I'*len(w),b,0x800,*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='descriptor');a=p.parse_args();a.output.write_bytes(image(a.mode))
