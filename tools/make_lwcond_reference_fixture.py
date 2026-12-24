#!/usr/bin/env python3
"""Authored PPC64 guest: real imported mutex/condition calls on static RW controls."""
import argparse
from pathlib import Path
import struct
from make_libc_import_fixture import image as template

NIDS = (0x2f85c0ef, 0xc3476d0c, 0x1573dc3f, 0x1bc200f4,
        0xda0eb71a, 0x1c9a942c, 0xef87a695, 0xe9a1bd84, 0x2a6d9d51)

def image():
    b = bytearray(template())
    wrapper = bytes(b[0xb00:0xb3c])
    b.extend(bytes(0xe80-len(b)))
    def put(off, fmt, *values):
        struct.pack_into('>'+fmt, b, off, *values)
    # Two named import records; first has nine real sysPrxForUser imports.
    put(0x140+6, 'H', len(NIDS))
    put(0x16c+16, 'III', 0x101b0, 0x101d0+4*len(NIDS), 0x23000+4*len(NIDS))
    put(0x1d0, '10I', *NIDS, 0xdc09357e)
    put(64+56+32, 'Q', 40)
    for i in [4,5]: put(0x500+i*64+32, 'Q', 40)
    # Expand only own RX wrapper extent; disjoint from mutable static RW.
    put(64+3*56+32, 'QQ', 0x680, 0x680)
    put(0x500+64+32, 'Q', 0x680)
    for i in range(10):
        off=0xb00+64*i
        b[off:off+len(wrapper)]=wrapper
        put(off+5*4,'I',0x81293000+i*4)
        put(0x300+4*i,'I',0x18300+64*i)
    put(0x9e0,'II8s',2,0x10,b'MUTEXREF')
    put(0x9f0,'8s', b'CONDREF!')
    w=[];fails=[]
    def add(*xs): w.extend(xs)
    def imm(r,n):
        if -32768<=n<=32767:add(0x38000000|r<<21|(n&65535))
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def rc(expected=0):
        if expected:imm(7,expected);add(0x7c033800) # cmpw r3,r7
        else:add(0x2c030000)
        fails.append(len(w));add(0)
    def call(i,a=0x23040,b=0,c=0):
        imm(3,a);imm(4,b);imm(5,c);add(0x48000001|((0x300+64*i-len(w)*4)&0x03fffffc))
    imm(1,0x23f00);imm(2,0x1354)
    call(0,b=0x181e0);rc()
    call(4,0x23060,0x23040,0x181f0);rc()
    call(2);rc();call(2);rc()
    call(6,0x23060);rc();call(7,0x23060);rc()
    call(8,0x23060,50);rc(0x8001000b)
    call(3);rc();call(3);rc()
    call(5,0x23060);rc();call(1);rc()
    add(0x38600000,0x48000008)
    fail=len(w);add(0x38600009,0x39600003,0x44000002)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    assert len(w)*4<0x1e0
    put(0x800, f'{len(w)}I', *w)
    return bytes(b)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.parse_args().output.write_bytes(image())
