#!/usr/bin/env python3
"""Authored CPU-owned metadata fixture; a draw is always refused."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
MODES=('valid','clip-all','cache-ni','draw-valid','draw-split','draw-three','bad-clip','bad-high-clip','bad-cache','bad-ni','bad-index-dma','bad-index-align','bad-index-range','duplicate-index','bad-mask','no-attribute','bad-index','bad-range-start','bad-count','bad-end','truncated','bad-topology','late-tail','prior-commit','strict-disabled')
def image(mode):
    assert mode in MODES
    b=bytearray(base());struct.pack_into('>IIIII',b,0x1d0,0x15bae46b,0xa547adde,0xe315a0b2,0x21ac3697,0x21397818)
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
        add(0x3a300000|offset,0x922f0008,0x7c0004ac);imm(18,0x1000+offset);add(0x92550000)
    def write_local(at,v):imm(18,v);add(0x92560000|at)
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
    imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
    # BE16 0,1,2. Source words and guards must remain unchanged.
    write_local(0x2fc,0x17931579);write_local(0x300,0x00000001);write_local(0x304,0xffff1234 if mode=='bad-index' else 0x00021234);write_local(0x308,0x57139751)
    for i in range(9):write_local(0x400+4*i,0x3f800000)
    if mode!='no-attribute':emit([0x41740,0xc32,0x41680,0x400])
    emit([0x41ff0,0 if mode=='bad-mask' else 1])
    clip=0x210210 if mode=='clip-all' else 3 if mode=='bad-clip' else 0x1000000 if mode=='bad-high-clip' else 0
    emit([0x41478,clip])
    if mode in ('cache-ni','bad-ni'):emit([0x400c1714,0,1 if mode=='bad-ni' else 0,0])
    else:emit([0x41714,1 if mode=='bad-cache' else 0])
    off=0x301 if mode=='bad-index-align' else 0x20000000 if mode=='bad-index-range' else 0x300
    emit([0x8181c,off,0x11 if mode=='bad-index-dma' else 0x10])
    if mode=='duplicate-index':emit([0x8181c,off,0x10])
    if mode=='late-tail':emit([0x4abcd,0])
    if mode in ('draw-valid','draw-split','draw-three','bad-mask','no-attribute','bad-index','bad-range-start','bad-count','bad-end','truncated','bad-topology'):
        emit([0x41808,4 if mode=='bad-topology' else 5])
        if mode=='draw-split':emit([0x41824,0,0x40041824,0x01000001])
        elif mode=='draw-three':emit([0x400c1824,0,1,2])
        elif mode=='truncated':emit([0x40081824,0x02000000])
        else:emit([0x40041824,0x02000001 if mode=='bad-range-start' else 0x01000000 if mode=='bad-count' else 0x02000000])
        if mode!='truncated':emit([0x41808,1 if mode=='bad-end' else 0])
    if mode!='truncated':emit([0x40050,0x11223344])
    if mode=='prior-commit':
        publish();add(0x82750004);eq(19,0x1000+offset)
        emit([0x41478,0x210210,0x41714,0,0x8181c,0x300,0x10,0x4abcd,0])
    publish();imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,(mode,len(w)*4)
    struct.pack_into('>'+'I'*len(w),b,0x800,*w);return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='valid');a=p.parse_args();a.output.write_bytes(image(a.mode))
