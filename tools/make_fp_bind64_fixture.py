#!/usr/bin/env python3
"""CPU-generated owned FP binding metadata fixture; never executes shaders."""
import argparse
import struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base

MODES=('valid','zero-coords','centroid','max-temps','bad-dma','bad-alignment','bad-high','flow','bad-op','bad-src','half-dst','half-temp','precision','bad-nodst','reserved-input','no-end','missing-coord','duplicate-coord','unused-coord','bad-coord','bad-count','bad-control','few-temps','many-temps','missing-control','coord-before','control-before','second-bind','late-tail','draw-tail','overlap-surface','late-overlap','prior-commit','transfer-valid','transfer-late-tail','transfer-bad-control')
PAYLOAD=(0x01234567,0x89abcdef,0x10203040)
INITIAL=(0xaaaabbbb,0xccccdddd,0x11112222,0x33334444)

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
    def write_local(at,v):imm(18,v);add(0x92560000|at)
    def swap(v):return ((v&65535)<<16)|(v>>16)
    def program(at):
        # MOV R3 from TEX2, followed by MOV R0 from one inline literal + END.
        a=(0x01001e00|(3<<1)|(6<<13)); v=0x1c9dc801; c=0x0001c800; d=c
        if mode in ('zero-coords','max-temps','half-temp'):
            a&=~(15<<13);v&=~3
            if mode=='max-temps':v|=63<<2
            if mode=='half-temp':v|=0x100
        if mode=='flow':c|=0x80000000
        if mode=='bad-op':a=(a&~(63<<24))|(63<<24)
        if mode=='bad-src':v|=3
        if mode=='half-dst':a|=0x80
        if mode=='precision':a|=1<<22
        if mode=='bad-nodst':a|=1<<30
        if mode=='reserved-input':a=(a&~(15<<13))|(12<<13)
        write_local(at-4,0x10293847)
        for j,q in enumerate((a,v,c,d,0x01001e00|(mode!='no-end'),0x1c9dc802,0x0001c800,0x0001c800)):
            write_local(at+4*j,swap(q))
        for j,q in enumerate(INITIAL):write_local(at+32+4*j,q)
        write_local(at+48,0x10293847 if mode!='no-end' else 0)
    def surface():
        emit([0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
              0x180208,0x02020148,64,0x100,0x300,0,64,0x4022c,64,0x100280,64,64,0,0,
              0x40220,1,0x402b8,0,0x80200,0x00040000,0x00040000,0x41d88,0x1004])
    def transfer(dst):
        aligned=dst&~0x3f;point=(dst&0x3f)>>2
        emit([0x46188,0xfeed0000,0x4630c,aligned,0x86300,0xb,0x10001000,0xca304,point,0x10003,0x10003,0x10a400,*PAYLOAD,0])
    def bind(at,second=False):
        address=at|1
        if not second:
            if mode=='bad-dma':address=at|2
            if mode=='bad-alignment':address=at|0x11
            if mode=='bad-high':address|=0x20000000
        emit([0x408e4,address])
        if mode not in ('zero-coords','max-temps','half-temp'):
            if mode=='coord-before': pass
            elif mode!='missing-coord':
                coord=0x11 if mode=='centroid' else 2 if mode=='bad-coord' else 1
                if mode=='bad-count':emit([0x80b48,coord,0])
                else:emit([0x40b48,coord])
                if mode=='duplicate-coord':emit([0x40b48,0])
                if mode=='unused-coord':emit([0x40b44,0])
        control=0x4000440
        if mode=='max-temps':control=0x40000440
        if mode in ('few-temps', 'transfer-bad-control') or second:control=0x3000440
        if mode=='many-temps':control=0x41000440
        if mode=='bad-control':control|=0x80
        if mode!='missing-control':emit([0x41d60,control])
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
    imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
    at=0x140;program(at)
    if mode=='overlap-surface':surface()
    if mode.startswith('transfer-') or mode=='prior-commit':transfer(at+32)
    if mode=='coord-before':emit([0x40b48,1])
    if mode=='control-before':emit([0x41d60,0x4000440])
    bind(at)
    if mode=='second-bind':bind(at)
    if mode=='late-overlap':surface()
    if mode in ('late-tail','transfer-late-tail'):emit([0x41478,0])
    if mode=='draw-tail':emit([0x41808,5])
    emit([0x40050,0x11223344])
    if mode=='prior-commit':
        publish();add(0x82750004);eq(19,0x1000+offset)
        bind(at,True);emit([0x40050,0x33445566])
    publish();imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,(mode,len(w)*4)
    struct.pack_into('>'+'I'*len(w),b,0x800,*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='valid');a=p.parse_args();a.output.write_bytes(image(a.mode))
