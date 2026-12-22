#!/usr/bin/env python3
"""Compact guest validates old void flip append, with no PUT update."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','preinit','no-reset','no-buffer','wrong-context','invalid-id','near-end','publish'),default='normal');a=p.parse_args()
b=bytearray(base())
struct.pack_into('>IIIII',b,0x1d0,0x15bae46b,0xb2e761d4,0xa53d12ae,0x21397818,0xa547adde)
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
def sys(n):imm(11,n);add(0x44000002)
imm(14,0x23040)
if a.mode=='preinit':args(0x60000000,0);call(3)
args(0x100000,0x400,0x23040);sys(348);eq(3,0)
args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
add(0x81ee0004) # r15 actual context ptr
if a.mode!='no-buffer':args(0,0,5120,1280,720);call(2);eq(3,0)
if a.mode!='no-reset':call(1)
add(0x820f0008) # r16 current
if a.mode=='near-end':
    add(0x820f0004,0x3a10fffc,0x920f0008)
imm(18,0xface1234);add(0x92500000,0x92500004)
args(0x60000004 if a.mode=='wrong-context' else 0x60000000,8 if a.mode=='invalid-id' else 0);call(3)
same(3,15) # void ABI
add(0x82700000);imm(17,0x0004feac);same(19,17)
add(0x82700004);eq(19,0)
add(0x826f0008,0x3a300008);same(19,17)
call(4);add(0x82430000);eq(18,0x1000);add(0x82430004);eq(18,0x1000)
if a.mode=='publish':
    imm(18,0x1008);add(0x92430000) # genuine guest PUT, consumer must stop unsupported
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into('>'+'I'*len(w),b,0x800,*w);a.output.write_bytes(b)
