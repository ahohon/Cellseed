#!/usr/bin/env python3
"""Compact guest validating sysutil registration and two empty queue polls."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','invalid-slot','null','bad-pointer','unaligned','bad-entry','bad-toc','check'),default='check');a=p.parse_args()
b=bytearray(base());b[0x1b0:0x1be]=b'cellSysutil\0'.ljust(14,b'\0')
struct.pack_into('>IIIII',b,0x1d0,0x9d98afa0,0x02ff3c1b,0x189a74da,0xe558748d,0x12345678)
w=[];fails=[]
def add(*a):w.extend(a)
def imm(r,n):
    n&=0xffffffff
    if n<32768:add(0x38000000|r<<21|n)
    else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
def same(a,b):add(0x7c000278|a<<21|10<<16|b<<11);eq(10,0)
def call(i):add(0x48000001|((0x500+i*64-len(w)*4)&0x03fffffc))
def args(*args):
    for r,n in enumerate(args,3):imm(r,n)
# Actual ELFv1 descriptor from main entry (never invoked by registration).
args(0,0x23030,0x1234);call(0);eq(3,0)
args(3,0x23030,0x5678);call(0);eq(3,0)
args(0,0x23030,0x9999);call(0);eq(3,0) # replacement
args(3);call(1);eq(3,0)
args(3);call(1);eq(3,0) # already empty
if a.mode=='invalid-slot':
    args(4,0x23030,0);call(0);imm(17,0x8002b102);same(3,17)
    args(4);call(1);imm(17,0x8002b102);same(3,17)
elif a.mode=='check':
    args(0x1234);call(2);eq(3,0)
    args(0x5678);call(2);eq(3,0)
elif a.mode!='normal':
    desc={'null':0,'bad-pointer':0x23ffc,'unaligned':0x23031,'bad-entry':0x23040,'bad-toc':0x23040}[a.mode]
    if a.mode in ('bad-entry','bad-toc'):
        imm(14,desc);imm(18,0x23040 if a.mode=='bad-entry' else 0x18000);add(0x924e0000)
        imm(18,0x1355 if a.mode=='bad-toc' else 0x1354);add(0x924e0004)
    args(0,desc,0);call(0)
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);imm(11,3);add(0x44000002)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into('>'+'I'*len(w),b,0x800,*w);a.output.write_bytes(b)
