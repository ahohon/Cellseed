#!/usr/bin/env python3
"""Compact guest ELF with genuine cellSysutil FStub imports (never external code)."""
from make_gcm_first_segment_fixture import image as base
import struct
from pathlib import Path
import sys
b=bytearray(base())
b[0x1b0:0x1be]=b'cellSysutil\0'.ljust(14,b'\0')
struct.pack_into('>IIIII',b,0x1d0,0x887572d5,0xe558748d,0x0bae8772,0x15b0b0cd,0x12345678)
w=[];fails=[]
def add(*a):w.extend(a)
def imm(r,n):
    n&=0xffffffff
    if n<32768:add(0x38000000|r<<21|n)
    else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
def stw(r,o):add(0x90000000|r<<21|14<<16|o)
def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
def word(o,n):
    add(0x80000000|16<<21|14<<16|o);imm(17,n);add(0x7e0a8a78);eq(10,0)
def call(i):add(0x48000001|((0x500+i*64-len(w)*4)&0x03fffffc))
def args(a,b,c=0,d=0):
    for r,n in enumerate((a,b,c,d),3):imm(r,n)
dst=0x23040
imm(14,dst)
imm(18,0xa5a5a5a5)
for o in range(0,20,4):stw(18,o)
args(0,0,dst);call(0);eq(3,0)
word(0,0x0001a5a5);word(4,0xa5a5a5a5);word(8,0x02010002);word(12,0xa5a50001);word(16,0xa5a5a5a5)
imm(18,0x01010100);stw(18,0);imm(18,7680);stw(18,12)
args(0,dst);call(2);eq(3,0);word(0,0x01010100);word(12,7680)
args(0,0,dst+32);call(0);eq(3,0);word(40,0x01010001)
args(0,dst+32,dst+16);call(3);eq(3,0)
word(32,0x01010100);word(36,0);word(40,0);word(44,7680);word(16,0)
imm(3,0);add(0x48000008)
failure=len(w);imm(3,9);imm(11,3);add(0x44000002)
for i in fails:w[i]=0x40820000|((failure-i)*4)
assert len(w)*4<0x500
struct.pack_into('>'+'I'*len(w),b,0x800,*w)
Path(sys.argv[1]).write_bytes(b)
