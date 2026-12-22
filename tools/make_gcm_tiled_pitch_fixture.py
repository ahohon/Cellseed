#!/usr/bin/env python3
"""Owned synthetic compact guest exercising real GCM tiled-pitch import ABI."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
p.add_argument("--mode",choices=("valid","preinit","wide"),default="valid")
a=p.parse_args()
b=bytearray(base())
struct.pack_into(">IIIII",b,0x1d0,0x15bae46b,0x055bd74d,0xa547adde,0x21ac3697,0x21397818)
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
imm(14,0x23040)
if a.mode=="preinit":args(2);call(1)
args(0x100000,0x400,0x23040);sys(348);eq(3,0)
args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
add(0x81ee0004,0x820f0008) # actual context r15, current r16
imm(18,0xface1234);add(0x92500000,0x92500004) # sentinel, not published
if a.mode=="valid":
    imm(19,0);imm(20,65537)
    loop=len(w)
    add(0x7e639b78) # mr r3,r19
    call(1)
    add(0x3a730001,0x7c13a000) # addi r19,r19,1; cmpw r19,r20
    add(0x40820000|((loop-len(w))*4&0xfffc)) # bne loop
    for v in (65537,65538,0x7fffffff,0xffffffff):
        args(v);add(0x78630020);call(1);eq(3,0)
elif a.mode=="wide":
    args(5120);call(1);eq(3,5120)
    args(1);add(0x786307c6,0x60631400)
    call(1)
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into(">"+"I"*len(w),b,0x800,*w);a.output.write_bytes(b)
