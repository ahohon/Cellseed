#!/usr/bin/env python3
"""Owned first-pair report model probes, not original FIFO or GPU timing."""
import argparse
import struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base

MODES=('begin','pair','split','split-end','f3','split-f3','tail','clear-tail','end-first','end-without-clear',
       'duplicate-begin','duplicate-end','second-clear','clear-before-begin','other-mask','bad-type','bad-type2',
       'bad-index','misaligned-offset','big-offset','bad-count','nonincrement','truncated','counter-enable',
       'query-dma','tamper-driver','tamper-sentinel','tamper-prior','late-repeat')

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
    def publish(ref=None):
        if ref is not None:emit([0x40050,ref])
        add(0x3a300000|offset,0x922f0008,0x7c0004ac)
        imm(18,0x1000+offset);add(0x92550000)
    def report(index):emit([0x41800,0x01000000+16*index])
    def descriptor():
        # Owned 4x4 color/depth layout. Source emission order, not original data.
        emit([0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
              0x180208,0x02020145,64,0x100,0x300,0x100,64,0x4022c,64,
              0x100280,64,64,0x100,0x100,0x40220,1,0x402b8,0,
              0x80200,0x00040000,0x00040000,0x41d88,0x1004,
              0x40324,0x01010101,0x40370,0,0x808c0,0x00040000,0x00040000,
              0x41d90,0x00fe0100,0x41d8c,0xffffff00])
    def clear(mask=3):emit([0x41d94,mask,0x40100,0])
    def fill(at,seed):
        add(0x3af60000|at);imm(18,seed);imm(24,64)
        loop=len(w);add(0x92570000,0x3af70004,0x3b18ffff,0x2c180000)
        add(0x40820000|(((loop-len(w))*4)&0xfffc))
    def tamper(addr,value):
        imm(26,addr);imm(18,value);add(0x925a0000)
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
    imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
    fill(0x100,0x11223344);fill(0x300,0x55667788);fill(0x500,0xdeadbeef)
    imm(18,0x10293847)
    for at in (0x0fc,0x200,0x2fc,0x400,0x4fc,0x600):add(0x92560000|at)
    if mode=='begin':report(0);publish(0x11223344)
    elif mode in ('pair','split','split-end','f3','split-f3','tail','clear-tail','duplicate-end','second-clear','other-mask','tamper-prior','late-repeat'):
        report(0)
        if mode in ('split','split-f3','tamper-prior'):publish(0x11223344)
        if mode=='tamper-prior':tamper(0x60301404,0x12345678)
        descriptor();clear(0xf3 if mode in ('f3','split-f3') else 1 if mode=='other-mask' else 3)
        if mode=='second-clear':clear(3)
        if mode=='split-end':publish(0x11223344)
        if mode!='clear-tail':report(1)
        if mode=='duplicate-end':report(1)
        if mode in ('tail','clear-tail'):emit([0x41808,5])
        publish(0x55667788)
        if mode=='late-repeat':report(0);publish(0xaabbccdd)
    elif mode=='clear-before-begin':descriptor();clear();publish(0x55667788)
    elif mode=='end-first':report(1);publish(0x55667788)
    elif mode=='end-without-clear':report(0);report(1);publish(0x55667788)
    elif mode=='duplicate-begin':report(0);report(0);publish(0x55667788)
    elif mode in ('tamper-driver','tamper-sentinel'):
        tamper(0x60200034,0x1000) if mode=='tamper-driver' else tamper(0x6030141c,0xabcdef01)
        report(0);publish(0x55667788)
    elif mode=='truncated':emit([0x41800]);publish()
    else:
        emit({'bad-type':[0x41800,0x10000000],'bad-type2':[0x41800,0x02000000],
              'bad-index':[0x41800,0x01000020],'misaligned-offset':[0x41800,0x01000001],
              'big-offset':[0x41800,0x01008000],'bad-count':[0x81800,0x01000000,0x01000010],
              'nonincrement':[0x40041800,0x01000000],'counter-enable':[0x417cc,1],
              'query-dma':[0x401a8,0xfeed0001]}[mode]);publish(0x55667788)
    imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,(mode,len(w)*4)
    struct.pack_into('>'+'I'*len(w),b,0x800,*w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='begin');a=p.parse_args();a.output.write_bytes(image(a.mode))
