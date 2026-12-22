#!/usr/bin/env python3
"""Owned synthetic compact guest exercising real GCM tile-info import ABI."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument("output",type=Path)
p.add_argument("--mode",choices=("valid","preinit","wide","main","comp","zero-size","zero-pitch","unsupported-pitch","range","wide-location","wide-offset","wide-size","wide-pitch","wide-comp","wide-base","wide-bank","overflow-range"),default="valid")
a=p.parse_args()
b=bytearray(base())
struct.pack_into(">IIIII",b,0x1d0,0x15bae46b,0xbd100dbc,0xa547adde,0x21ac3697,0x21397818)
# Owned base wrapper used r9/r10 as scratch: real eight-argument call
# needs both preserved. Rewrite only the owned tile thunk with r11/r0.
struct.pack_into(">15I",b,0xd40,0x7c0802a6,0xf821ffc1,0xf8010010,0xf8410018,
    0x3d600002,0x816b3004,0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,
    0xe8410018,0xe8010010,0x38210040,0x7c0803a6,0x4e800020)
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
if a.mode=="preinit":args(0,0,0,0x780000,0x1400,0,0,0);call(1)
args(0x100000,0x400,0x23040);sys(348);eq(3,0)
args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
add(0x81ee0004,0x820f0008) # actual context r15, current r16
imm(18,0xface1234);add(0x92500000,0x92500004) # sentinel, not published
# Every case after initialization has a previously committed descriptor.
if a.mode!="preinit":
    args(0,0,0,0x780000,0x1400,0,0,0);call(1);eq(3,0)
if a.mode=="valid":
    # Last slot, valid maximal base and bank, then replace slot 0.
    args(14,0,0x780000,0x3c0000,0x1400,0,2047,3);call(1);eq(3,0)
    args(0,0,0x10000,0x20000,0x200,0,7,2);call(1);eq(3,0)
    # Primary canonical invalid branches and precedence; observer verifies full r3.
    for values in (
        (15,0,0,0x10000,0x200,0,0,0),
        (0,0,0,0x10000,0x200,0,2048,0),
        (0,0,0,0x10000,0x200,0,0,4),
        (0,0,1,0x10000,0x200,0,0,0),
        (0,0,0,0x10001,0x200,0,0,0),
        (0,0,0,0x10000,0x201,0,0,0),
        (0,2,0,0x10000,0x200,0,0,0),
        (0,0,0,0x10000,0x200,6,0,0),
        (0,0,0,0x10000,0x200,13,0,0),
        (15,2,1,0x10001,0x201,13,2048,4),
        (0,2,1,0x10000,0x200,13,0,0)):
        args(*values);call(1)
elif a.mode!="preinit":
    values={"wide":(256,0,0,0x10000,0x200,0,0,0),
            "main":(0,1,0,0x10000,0x200,0,0,0),
            "comp":(0,0,0,0x10000,0x200,7,0,0),
            "zero-size":(0,0,0,0,0x200,0,0,0),
            "zero-pitch":(0,0,0,0x10000,0,0,0,0),
            "unsupported-pitch":(0,0,0,0x10000,0x100,0,0,0),
            "range":(0,0,0x0f900000,0x10000,0x200,0,0,0),
            "wide-location":(0,256,0,0x10000,0x200,0,0,0),
            "wide-offset":(0,0,1,0x10000,0x200,0,0,0),
            "wide-size":(0,0,0,1,0x200,0,0,0),
            "wide-pitch":(0,0,0,0x10000,1,0,0,0),
            "wide-comp":(0,0,0,0x10000,0x200,256,0,0),
            "wide-base":(0,0,0,0x10000,0x200,0,65536,0),
            "wide-bank":(0,0,0,0x10000,0x200,0,0,256),
            "overflow-range":(0,0,0xffff0000,0x10000,0x200,0,0,0)}[a.mode]
    args(*values)
    for mode,r in (("wide-offset",5),("wide-size",6),("wide-pitch",7)):
        if a.mode==mode:add(0x780007c6|r<<21|r<<16) # rldicr r,r,32,31
    if a.mode=="overflow-range":add(0x78a50020) # canonical u32
    call(1)
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into(">"+"I"*len(w),b,0x800,*w);a.output.write_bytes(b)
