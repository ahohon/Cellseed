#!/usr/bin/env python3
"""Owned CPU-generated FIFO literal storage tests, never an executed shader."""
import argparse
import struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base

MODES=('valid1','valid2','valid3','valid4','bad-dma','bad-align','bad-point','bad-size','bad-format','bad-pitch','bad-padding','bad-count','bad-header','instruction-target','outside-program','outside-local','flow','bad-op','bad-src','no-end','overlap','late-tail','no-bind','bad-bind','strict-binding','overlap-surface','late-overlap','overlap-texture','two-programs','prior-commit','draw-tail','truncate','too-many','too-long')
PAYLOAD=(0x01234567,0x89abcdef,0x10203040,0x50607080)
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
    def program(at,variant):
        # Format-only MOV with one active constant source, END. No shader
        # execution is performed in this test, only literal storage.
        a=0x01001e01;b=0x1c9dc802;c=0x0001c800;d=0x0001c800
        if variant=='flow':c|=0x80000000
        if variant=='bad-op':a=0x3f001e01
        if variant=='bad-src':b|=3
        if variant in ('no-end','too-long'):a&=~1
        write_local(at-4,0x10293847)
        for j,v in enumerate((a,b,c,d)):write_local(at+4*j,swap(v))
        for j,v in enumerate(INITIAL):write_local(at+16+4*j,v)
        write_local(at+32,0 if variant=='too-long' else 0x10293847)
    def surface():
        emit([0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
              0x180208,0x02020148,64,0x100,0x300,0,64,0x4022c,64,0x100280,64,64,0,0,
              0x40220,1,0x402b8,0,0x80200,0x00040000,0x00040000,0x41d88,0x1004])
    def texture():
        emit([0x81a00,0x100,0x1a529,0x41a10,0xaae4,0x41a18,0x00040004,0x41840,0x100010,
              0x41a0c,0x80060000,0x41a14,0x02022000,0x41a08,0x10030303])
    def transfer(dst,n,variant,values=PAYLOAD):
        aligned=dst&~0x3f;point=(dst&0x3f)>>2;padded=(n+1)&~1
        data=list(values[:n])+[0]*max(0,n-len(values));data.extend([0]*(padded-n))
        packet=[0x46188,0xfeed0000,0x4630c,aligned,0x86300,0xb,0x10001000,0xca304,point,0x10000|n,0x10000|n,(padded<<18)|0xa400,*data]
        if variant=='bad-dma':packet[1]=0xfeed0001
        if variant=='bad-point':packet[8]|=0x10000
        if variant=='bad-size':packet[10]=0x10002
        if variant=='bad-format':packet[5]=0xa
        if variant=='bad-pitch':packet[6]=0x20001000
        if variant=='bad-padding':packet[-1]=0xdeadbeef
        if variant=='bad-header':packet[11]=(padded<<18)|0x8400
        if variant=='truncate':packet.pop()
        emit(packet)
    def bind(at,variant=''):
        emit([0x408e4,at|(2 if variant=='bad-bind' else 1),0x41d60,0x02000440])
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
    imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
    at=0x140 if mode=='strict-binding' else 0x100
    program(at,mode)
    if mode=='two-programs':program(0x200,'')
    if mode=='overlap-surface':surface()
    if mode=='overlap-texture':texture()
    n=int(mode[-1]) if mode.startswith('valid') else 5 if mode=='bad-count' else 3
    dst=at if mode=='instruction-target' else at+32 if mode=='outside-program' else 0xf900000 if mode=='outside-local' else at+20 if mode=='bad-align' else at+16
    transfer(dst,n,mode)
    if mode=='overlap':transfer(dst,n,'')
    if mode=='too-many':
        # Copy the first canonical 16-word block 32 more times from the
        # guest's own command buffer with real PPC loads/stores; a bounded
        # parser must reject the 33rd before committing any prefix.
        assert offset==64
        add(0x38000000|26<<21|16<<16|offset);imm(27,32)
        outer=len(w);add(0x38000000|25<<21|16<<16);imm(28,16)
        inner=len(w);add(0x80000000|18<<21|25<<16,0x90000000|18<<21|26<<16,
                         0x38000000|25<<21|25<<16|4,0x38000000|26<<21|26<<16|4,
                         0x38000000|28<<21|28<<16|0xffff,0x2c000000|28<<16)
        add(0x40820000|(((inner-len(w))*4)&0xfffc))
        add(0x38000000|27<<21|27<<16|0xffff,0x2c000000|27<<16)
        add(0x40820000|(((outer-len(w))*4)&0xfffc));offset+=32*64
    if mode!='no-bind':bind(at,mode)
    if mode=='two-programs':transfer(0x210,2,'');bind(0x200)
    if mode=='late-overlap':surface()
    emit([0x40050,0x11223344])
    if mode=='prior-commit':
        publish();add(0x82750004);eq(19,0x1000+offset)
        transfer(at+16,4,'',(0xabcdef01,0x22222222,0x33333333,0x44444444));bind(at)
        emit([0x40050,0x55667788])
    if mode in ('late-tail','prior-commit'):emit([0x41d78,0x10])
    if mode=='draw-tail':emit([0x41808,5])
    publish();imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,(mode,len(w)*4)
    struct.pack_into('>'+'I'*len(w),b,0x800,*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='valid3');a=p.parse_args();a.output.write_bytes(image(a.mode))
