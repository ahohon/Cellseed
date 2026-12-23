#!/usr/bin/env python3
"""Generate bounded owned backend-label model fixtures (never original code)."""
import argparse, struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
MODES=('valid','ids-2-5','same-id','wrong-desc','overlap','bad-alias','late-nop','missing-tail','stale-slot')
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
    struct.pack_into('>Q',b,0x1200+56+32,0x400)
    full=mode.startswith('full-')
    width,height,pitch,color,depth=(1280,720,5120,0x0f57afc0,0x0ee72f40) if full else (4,4,64,0x100,0x300)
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
    id=2 if mode=='ids-2-5' else 0;second_id=5 if mode=='ids-2-5' else 7
    args(id,color+(0x800 if mode=='wrong-offset' else 0),pitch+(64 if mode=='wrong-pitch' else 0),width//2 if mode=='wrong-size' else width,height);call(2);eq(3,0)
    second_active=color if mode=='overlap' else other
    args(second_id,other+0x800 if mode=='wrong-desc' else second_active,pitch,width,height);call(2);eq(3,0)
    call(1);add(0x820f0008);call(4);add(0x3aa30000)
    if mode=='uncommitted':args(0);call(7)
    if mode in ('capacity-real','capacity-exact'):
        # Owned PPU fills the first-segment prefix with legal zero NOPs.
        # The complete accepted clear/flip ends eight or twelve bytes
        # before the exclusive end; no host writes/changes these controls.
        offset=0x6f10 if mode=='capacity-real' else 0x6f0c
        imm(19,offset//4);imm(18,0);add(0x3ad00000,0x7e6903a6)
        add(0x92560000,0x3ad60004,0x4200fff8)

    emit([0x41800,0x01000000])
    descriptor(first_color,first_color,0x00fe0100)
    emit([0x41d94,0xf3,0x40100,0])
    if mode!='without-report1':emit([0x41800,0x01000010])
    target=index*16
    if mode=='foreign-index':target=((index+1)&255)*16
    if mode=='misaligned':target+=1
    if mode=='out-of-range':target=0x1000
    v=label_value(index); encoded=(v&0xff00ff00)|((v>>16)&255)|((v&255)<<16)
    if mode!='standalone-release':emit([0x81d6c if mode=='wrong-offset-header' else 0x41d6c,target])
    if mode!='partial-offset':emit([0x41d74 if mode=='wrong-release-header' else 0x41d70,encoded])
    if mode=='duplicate-release':emit([0x41d6c,target,0x41d70,encoded])
    if mode=='split-flip':publish()
    if mode=='manual-flip':emit([0x4feac,id])
    else:
        add(0x3a300000|offset,0x922f0008)
        args(0x60000000,id);call(3);offset+=8
    publish()
    args(0x60000004 if mode=='wrong-context' else 0x60000000);call(5)
    if mode!='no-query':call(6);eq(3,1)
    args(201 if mode=='bad-duration' else 200);sys(141);eq(3,0)
    call(6);eq(3,0);call(1)
    args(2 if mode=='bad-index' else 0)
    call(7);eq(3,1);args(1);call(7);eq(3,3)
    # Previously appended wait is still unpublished; append new actual
    # guest commands to the physical current, not the old published GET.
    offset+=12
    emit([0x41800,0x01000000])
    descriptor(second_active,second_active if mode=='bad-alias' else first_color,0x00fd0200)
    emit([0x41d94,0xf3,0x40100,0,0x41800,0x01000010])
    value=(v+7)&0xffffffff
    enc=(value&0xff00ff00)|((value>>16)&255)|((value&255)<<16)
    emit([0x41d6c,target,0x41d70,enc])
    if mode!='missing-tail':
        add(0x3a300000|offset,0x922f0008)
        args(0x60000000,id if mode=='same-id' else second_id);call(3);offset+=8
    if mode=='late-nop':emit([0])
    publish()



    imm(3,0);add(0x48000008)
    failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,(mode,len(w)*4)
    struct.pack_into('>'+'I'*len(w),b,0x800,*w)
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('directory',type=Path);a=p.parse_args();d=a.directory;d.mkdir(parents=True,exist_ok=True)
    for mode in MODES: (d/f'{mode}.elf').write_bytes(image(mode,255))
    (d/'complete.stamp').write_text('9 owned two-frame fixtures\n')
