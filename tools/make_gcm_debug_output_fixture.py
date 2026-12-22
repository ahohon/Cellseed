#!/usr/bin/env python3
"""Owned synthetic compact guest exercising real GCM debug-output import ABI."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
p.add_argument("--mode",choices=("valid","preinit","zero","four","negative","wide"),default="valid")
a=p.parse_args()
b=bytearray(base())
struct.pack_into(">IIIII",b,0x1d0,0x15bae46b,0x51c9d62b,0xa547adde,0x21ac3697,0x21397818)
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
    for level in (1,2,3,2):
        args(level);call(1);eq(3,level) # void ABI, preserve argument
elif a.mode!="preinit":
    args(2);call(1);eq(3,2) # previously committed state
    if a.mode=="wide":
        args(1);add(0x786307c6,0x60630002) # rldicr r3,r3,32,31; ori 2 -> 0x100000002
    else:args({"zero":0,"four":4,"negative":-1}[a.mode])
    call(1) # natural invalid model stop
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into(">"+"I"*len(w),b,0x800,*w);a.output.write_bytes(b)
