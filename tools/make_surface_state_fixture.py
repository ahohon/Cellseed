#!/usr/bin/env python3
"""Compact guest publishes backed local surface descriptors, no memory clear."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','clear','draw','flip','bad-dma','bad-format','bad-target','pitch-small','pitch-align','offset-oob','offset-align','overlap','bad-log','bad-clip','bad-origin','inactive-pitch','bad-window','bad-shader-window','missing-descriptor','dma-only'),default='normal');a=p.parse_args()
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
# Guest-written local canaries: no setup operation may alter them.
imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
imm(18,0xcafe1234);add(0x92560000,0x92561ffc)
imm(18,0xdeadbeef);add(0x92562000,0x92563ffc)
if a.mode=='dma-only':
    emit([0x40194,0xfeed0000]);publish()
elif a.mode=='missing-descriptor':
    emit([0x40194,0xfeed0000,0x40208,0x05060148]);publish()
else:
    emit([0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
          0x180208,0x05060148,256,0,8192,0,64,0x4022c,256,
          0x100280,64,64,0,0,0x40220,1,0x402b8,0,
          0x80200,0x00400000,0x00200000,0x41d88,0x1020,
          0x408e4,0x101,0x41d60,0x02000440,
          0x40324,0x01010101,0,0x40050,0x11223344])
    publish()
    add(0x82750004);eq(19,0x1000+offset)
    add(0x82750008);imm(17,0x11223344);same(19,17)
    for off,value in ((0,0xcafe1234),(0x1ffc,0xcafe1234),(0x2000,0xdeadbeef),(0x3ffc,0xdeadbeef)):
        add(0x82760000|off);imm(17,value);same(19,17)
    if a.mode!='normal':
        emit([0x408e4,0x201,0x40050,0x55667788,0x40324,0x00010001])
        # Each reconfiguration is staged with earlier valid state and ref.
        emit({
            'clear':[0x41d94,0xf1],'draw':[0x41808,5],'flip':[0x4feac,0],
            'bad-dma':[0x40194,0xfeed0001],'bad-format':[0x40208,0x05060147],
            'bad-target':[0x40220,2],'pitch-small':[0x4020c,192],
            'pitch-align':[0x4020c,257],'offset-oob':[0x40210,0x0f8fffc0],
            'offset-align':[0x40210,4],'overlap':[0x40214,4096],
            'bad-log':[0x40208,0x05070148],'bad-clip':[0x40200,0],
            'bad-origin':[0x40200,0x00400001],'inactive-pitch':[0x4021c,128],
            'bad-window':[0x402b8,1],'bad-shader-window':[0x41d88,0x1021],
        }[a.mode]);publish()
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into('>'+'I'*len(w),b,0x800,*w);a.output.write_bytes(b)
