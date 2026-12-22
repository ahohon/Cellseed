#!/usr/bin/env python3
"""Compact guest publishes transactional masked color and depth/stencil clears."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','rollback-first','draw','flip','bad-mask','partial-color-write','depth-mask-zero','bad-scissor','plan-limit','no-color','no-surface','nonincrement','truncated'),default='normal');a=p.parse_args()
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
# 4x4 color/depth, 64-byte pitch, depth at 0x100. Initial patterns
# and per-row padding are explicit guest stores, not host setup.
imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
imm(18,0x11223344)
for y in range(4):
    for x in range(4):add(0x92560000| (64*y+4*x))
imm(18,0x55667788)
for y in range(4):
    for x in range(4):add(0x92560000| (0x100+64*y+4*x))
imm(18,0xdeadbeef)
for y in range(4):
    add(0x92560000| (64*y+16),0x92560000| (0x100+64*y+16))
if a.mode!='no-surface':
    emit([0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
          0x180208,0x02020148,64,0,0x100,0,64,0x4022c,64,
          0x100280,64,64,0,0,0x40220,1,0x402b8,0,
          0x80200,0x00040000,0x00040000,0x41d88,0x1004])
if a.mode!='no-color':emit([0x40324,0x01010101,0x41d90,0xa1b2c3d4])
emit([0x41d94,0xf1,0x40100,0])
if a.mode not in ('no-color','no-surface'):
    emit([0x808c0,0x00020001,0x00020001,0x41d90,0x01234567,
          0x41d8c,0x89abcd5a,0x4032c,0xf,0x41d94,0x92,0x41d94,1])
    if a.mode=='rollback-first':emit([0x41808,5])
emit([0x40050,0x11223344]);publish()
add(0x82750004);eq(19,0x1000+offset)
add(0x82750008);imm(17,0x11223344);same(19,17)
# Guest checks first and interior values plus padding before process exit.
if a.mode!="plan-limit":
    for off,value in ((0,0xa1b2c3d4),(68,0x0123c3d4),(0x100,0xffffff88),(0x144,0x89abcd8a),(16,0xdeadbeef),(0x110,0xdeadbeef)):
        add(0x82760000|off);imm(17,value);same(19,17)
if a.mode not in ('normal','rollback-first','no-color','no-surface'):
    # First fully accepted clear is committed. A second batch stages a
    # different clear and then deliberately fails; prior bytes must survive.
    emit([0x808c0,0x00040000,0x00040000,0x41d90,0x12345678,0x41d94,0xf0,0x40050,0x55667788])
    if a.mode=='plan-limit':
        imm(19,0x41d94);imm(18,0xf0)
        for i in range(16):
            add(0x92700000|offset,0x92500000|(offset+4));offset+=8
    else:emit({
        'draw':[0x41808,5],'flip':[0x4feac,0],'bad-mask':[0x41d94,0xf4],
        'partial-color-write':[0x40324,0x01000000,0x41d94,0xf0],
        'depth-mask-zero':[0x40a70,0,0x41d94,1],
        'bad-scissor':[0x408c0,0x00010008,0x41d94,0xf0],
        'plan-limit':[0x41d94,0xf0]*16,
        'nonincrement':[0x40041d94,0xf1],
        'truncated':[0x41d94],
    }[a.mode])
    publish()
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into('>'+'I'*len(w),b,0x800,*w);a.output.write_bytes(b)
