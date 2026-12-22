#!/usr/bin/env python3
"""Compact guest publishes point/line/stipple and explicit cache-invalidation metadata, no draw."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','begin','draw','flip','bad-point','bad-width','bad-bool','bad-factor','bad-mode','short-pattern','bad-invalidate','bad-invalidate-count','nonincrement','truncated'),default='normal');a=p.parse_args()
b=bytearray(base())
struct.pack_into('>IIIII',b,0x1d0,0x15bae46b,0xa547adde,0xe315a0b2,0x21ac3697,0x21397818)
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
imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
offset=0
def emit(values):
    global offset
    for value in values:
        imm(18,value);add(0x92500000|offset);offset+=4
def publish():
    add(0x3a300000|offset,0x922f0008,0x7c0004ac)
    imm(18,0x1000+offset);add(0x92550000)
emit([0x41ee0,0x40a00000,0x403b8,0x28,0x403bc,1,0x41db4,1,0x41db8,0x12340003,
      0x41838,1,0x4147c,1,0x41828,0x1b00,0x4182c,0x1b02,0x801480])
emit([1<<i for i in range(32)])
emit([0x400c1714,0,0,0,0x41714,0,0x40324,0x01010101,0,0x40050,0x11223344]);publish()
add(0x82750004);eq(19,0x1000+offset)
add(0x82750008);imm(17,0x11223344);same(19,17)
if a.mode!='normal':
    emit([0x41ee0,0x3f800000,0x41db4,0,0x40050,0x55667788,0x40324,0x00010001])
    emit({
        'begin':[0x41808,1],'draw':[0x41814,0x03000000],'flip':[0x4feac,0],
        'bad-point':[0x41ee0,0x7fc00000],'bad-width':[0x403b8,513],
        'bad-bool':[0x403bc,2],'bad-factor':[0x41db8,0x12340000],
        'bad-mode':[0x4182c,0x1b03],'short-pattern':[0x41480,1],
        'bad-invalidate':[0x400c1714,0,1,0],'bad-invalidate-count':[0x40081714,0,0],
        'nonincrement':[0x40041ee0,0x40a00000],
        'truncated':[0x400c1714,0,0],
    }[a.mode]);publish()
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into('>'+'I'*len(w),b,0x800,*w);a.output.write_bytes(b)
