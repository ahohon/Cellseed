#!/usr/bin/env python3
"""Generate bounded owned backend-label model fixtures (never original code)."""
import argparse, struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
MODES=('four','three','bad-tail','stale-slot','bad-id','rebind')
def label_value(index):return (0x12345678 + index * 0x0103070b) & 0xffffffff
def image(mode,index):
    assert mode in MODES and 0<=index<=255
    b=bytearray(base())
    struct.pack_into('>IIIII',b,0x1d0,0x15bae46b,0xb2e761d4,0xa53d12ae,0x21397818,0xa547adde)
    struct.pack_into('>H',b,0x146,8)
    struct.pack_into('>I',b,0x1e4,0x983fb9aa)
    b[0xe40:0xe40+60]=b[0xd00:0xd00+60]
    struct.pack_into('>I',b,0xe40+5*4,0x81293000+5*4)
    struct.pack_into('>I',b,0x314,0x18500+5*64)
    struct.pack_into('>I',b,0x1e8,0x72a577ce)
    b[0xe80:0xe80+60]=b[0xd00:0xd00+60]
    struct.pack_into('>I',b,0xe80+5*4,0x81293000+6*4)
    struct.pack_into('>I',b,0x318,0x18500+6*64)
    struct.pack_into('>I',b,0x1ec,0x5a41c10f)
    b[0xec0:0xec0+60]=b[0xd00:0xd00+60]
    struct.pack_into('>I',b,0xec0+5*4,0x81293000+7*4)
    struct.pack_into('>I',b,0x31c,0x18500+7*64)
    w=[];fails=[];offset=0;table_at=0x400
    struct.pack_into('>Q',b,0x1200+56+32,0x500)
    full=mode.startswith('full-')
    width,height,pitch,color,depth=(1280,720,5120,0x0f57afc0,0x0ee72f40) if full else (4,4,64,0x100,0x300)
    def add(*a):w.extend(a)
    def imm(r,n):
        n&=0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
    def call(i):add(0x48000001|((-0xb00+i*64-len(w)*4)&0x03fffffc))
    def args(*args):
        for r,n in enumerate(args,3):imm(r,n)
    def sys(n):imm(11,n);add(0x44000002)
    def emit(values):
        nonlocal offset,table_at
        # The owned PPU copies a private guest data table via real loads and
        # stores, not host FIFO publication or direct modeled command writes.
        if len(values)>=8:
            struct.pack_into('>'+'I'*len(values),b,table_at,*values)
            imm(22,0x23000+table_at-0x300);add(0x3af00000|offset)
            imm(19,len(values));add(0x7e6903a6)
            add(0x82560000,0x92570000,0x3ad60004,0x3af70004,0x4200fff0)
            table_at+=len(values)*4;offset+=len(values)*4
        else:
            for value in values:
                imm(18,value);add(0x92500000|offset);offset+=4
    def publish():
        add(0x3a300000|offset,0x922f0008,0x7c0004ac)
        imm(18,0x1000+offset);add(0x92550000)
    first_color=color;other=0x500
    def descriptor(active,alias,shade):
        fmt=((height.bit_length()-1)<<24)|((width.bit_length()-1)<<16)|0x145
        d=depth
        scissor=width
        emit([0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
              0x180208,fmt,pitch,active,d,alias,64,0x4022c,pitch,
              0x100280,64,64,alias,alias,0x40220,1,0x402b8,0,
              0x80200,width<<16,height<<16,0x41d88,0x1000|height,
              0x40324,0x01010101,0x40370,0,0x808c0,scissor<<16,height<<16,
              0x41d90,shade,0x41d8c,0xffffff00])
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004)
    first_id=2;second_id=5
    args(first_id,first_color,pitch,width,height);call(2);eq(3,0)
    args(second_id,other,pitch,width,height);call(2);eq(3,0)
    call(1);add(0x820f0008);call(4);add(0x3aa30000)
    total=5 if mode=='four' else 4 if mode=='three' else 3
    for frame in range(1,total+1):
        if mode=='rebind' and frame==3:args(first_id,other+0x800,pitch,width,height);call(2)
        active=first_color if frame%2 else other
        id=first_id if frame%2 else second_id
        emit([0x41800,0x01000000])
        descriptor(active,first_color,((255-frame)<<16)|(frame<<8))
        emit([0x41d94,0xf3,0x40100,0,0x41800,0x01000010])
        value=(label_value(index)+7*(frame-1))&0xffffffff
        enc=(value&0xff00ff00)|((value>>16)&255)|((value&255)<<16)
        emit([0x41d6c,index*16,0x41d70,enc])
        add(0x3a300000|offset,0x922f0008)
        args(0x60000000,second_id if mode=='bad-id' and frame==3 else id);call(3);offset+=8
        if mode=='bad-tail' and frame==3:emit([0])
        publish()
        args(0x60000000);call(5);offset+=12
        call(6);eq(3,1)
        args(200);sys(141);eq(3,0)
        call(6);eq(3,0);call(1)
        args(0);call(7);eq(3,3*frame-2);args(1);call(7);eq(3,3*frame)
    imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    # New owned executable segment, keeping original import wrappers and
    # guest tables unchanged. Branches relocate from original 0x18500 stubs.
    code_bytes=len(w)*4
    struct.pack_into('>H',b,56,6)
    struct.pack_into('>I',b,0x330,0x19000)
    struct.pack_into('>IIQQQQQQ',b,0x1200+5*56,1,5,0x1400,0x19000,0x19000,code_bytes,code_bytes,0x100)
    b.extend(bytes(code_bytes));struct.pack_into('>'+'I'*len(w),b,0x1400,*w)
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('directory',type=Path);a=p.parse_args();d=a.directory;d.mkdir(parents=True,exist_ok=True)
    for mode in MODES: (d/f'{mode}.elf').write_bytes(image(mode,255))
    (d/'complete.stamp').write_text('6 owned repeatable-frame fixtures\n')
