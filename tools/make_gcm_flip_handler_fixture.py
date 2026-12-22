#!/usr/bin/env python3
"""Owned synthetic compact guest exercising real GCM flip-handler import ABI."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
p.add_argument("--mode",choices=("valid","preinit","unaligned","unmapped","wide","nonexec","entry-misaligned","entry-trap","toc-wrong","toc-unaligned","toc-unmapped","toc-executable"),default="valid")
a=p.parse_args()
b=bytearray(base())
struct.pack_into(">IIIII",b,0x1d0,0x15bae46b,0xa41ef7e8,0x4524cccd,0x21ac3697,0x21397818)
# Owned base wrapper used r9/r10 as scratch: real eight-argument call
# needs both preserved. Rewrite only the owned tile thunk with r11/r0.
struct.pack_into(">15I",b,0xd40,0x7c0802a6,0xf821ffc1,0xf8010010,0xf8410018,
    0x3d600002,0x816b3004,0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,
    0xe8410018,0xe8010010,0x38210040,0x7c0803a6,0x4e800020)
# Owned fixture has a genuine readable data anchor, +0x8000 TOC bias,
# and file-backed executable callbacks. A callback invocation would exit
# guest status99/98 instead of running the caller's normal path.
toc=0x2f0a0 if a.mode=="toc-unmapped" else 0x20480 if a.mode=="toc-executable" else 0x2b0a0
struct.pack_into(">I",b,0x334,toc)
struct.pack_into(">III",b,0xc80,0x38600063,0x39600003,0x44000002)
struct.pack_into(">III",b,0xc90,0x38600062,0x39600003,0x44000002)
w=[];fails=[]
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
imm(17,0x23080)
def word(off,value):imm(18,value);add(0x92510000|off)
word(0,0x18480);word(4,toc);word(8,0x18490);word(12,toc);word(0x20,0x12345678)
if a.mode=="preinit":args(0x23080);call(1)
imm(14,0x23040)
args(0x100000,0x400,0x23040);sys(348);eq(3,0)
args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
add(0x81ee0004,0x820f0008)
imm(18,0xface1234);add(0x92500000,0x92500004)
if a.mode in ("toc-unmapped","toc-executable"):
    args(0x23080);call(1)
elif a.mode!="preinit":
    args(0x23080);call(1)
    if a.mode=="valid":
        for ptr in (0x23088,0,0,0x23080):args(ptr);call(1)
    else:
        if a.mode=="nonexec":word(8,0x23080)
        elif a.mode=="entry-misaligned":word(8,0x18491)
        elif a.mode=="entry-trap":word(8,0x1ff0010)
        elif a.mode=="toc-wrong":word(12,toc+4)
        elif a.mode=="toc-unaligned":word(12,toc+1)
        if a.mode=="wide":args(1);add(0x786307c6,0x60633088)
        else:args({"unaligned":0x23089,"unmapped":0x40000000}.get(a.mode,0x23088))
        call(1)
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into(">"+"I"*len(w),b,0x800,*w);a.output.write_bytes(b)
