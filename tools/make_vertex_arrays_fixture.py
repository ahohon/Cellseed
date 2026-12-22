#!/usr/bin/env python3
"""Compact guest publishes bounded vertex array bindings, no vertex fetch."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','draw','flip','bad-type','bad-count','bad-stride','bad-alignment','bad-frequency','bad-index-span','main-memory','offset-oob','rebind-oob','nonincrement','truncated','missing-format'),default='normal');a=p.parse_args()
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
if a.mode=='missing-format':
    emit([0x41680,0]);publish()
else:
    emit([0x81740,0x1032,0x0822,
          0x41680,0x100,0x4174c,0x1044,0x4168c,0x10c,
          0x4177c,0x0412,0x416bc,0x0f8ffffc,
          0x41ff0,9,0x81e9c,5,5,0x100b80,13,14,15,16,
          0x40324,0x01010101,0,0x40050,0x11223344])
    publish()
    add(0x82750004);eq(19,0x1000+offset)
    add(0x82750008);imm(17,0x11223344);same(19,17)
    if a.mode!='normal':
        emit([0x41680,0x200,0x41ff0,5,0x41e9c,7,0x40050,0x55667788,0x40324,0x00010001])
        emit({
            'draw':[0x41808,5],'flip':[0x4feac,0],
            'bad-type':[0x41740,0x1033],'bad-count':[0x41740,0x1052],
            'bad-stride':[0x41740,0x0832],'bad-alignment':[0x41680,0x101],
            'bad-frequency':[0x41740,0x11032],
            'bad-index-span':[0x8177c,0x0412,0x0412],
            'main-memory':[0x41680,0x80000000],
            'offset-oob':[0x41680,0x0f8ffff8],
            'rebind-oob':[0x4177c,0x0822],
            'nonincrement':[0x40041740,0x1032],
            'truncated':[0x81740,0x1032],
        }[a.mode]);publish()
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into('>'+'I'*len(w),b,0x800,*w);a.output.write_bytes(b)
