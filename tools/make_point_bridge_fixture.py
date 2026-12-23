#!/usr/bin/env python3
"""Owned bounded POINTS ELF: genuine guest FIFO and local shader/vertex writes."""
import argparse,struct
from pathlib import Path
from make_gcm_first_segment_fixture import image as base
p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','after-flip','after-draw','bad-begin','bad-count','bad-index-wrap','no-end','alias','bad-shader','two','two-bad-position','two-bad-range','two-flip','two-state','flip-good','flip-wrong-id','flip-wrong-desc','flip-early','flip-unknown','flip-second-fail','flip-duplicate','flip-no-reset','triangles','triangles-bad-edge','triangles-bad-color','triangles-bad-count','triangles-bad-tail','triangles-bad-shader','texture','texture-bad-format','texture-bad-control','texture-bad-alias','texture-bad-shader','texture-bad-tie','texture-bad-second-uv','texture-bad-tail'),default='normal');a=p.parse_args()
b=bytearray(base())
flip=a.mode.startswith('flip-')
tex=a.mode.startswith('texture')
tri=a.mode.startswith('triangles') or tex
struct.pack_into('>IIIII',b,0x1d0,0x15bae46b,0xa547adde,*( (0xa53d12ae,0xb2e761d4,0x72a577ce) if flip else (0xe315a0b2,0x21ac3697,0x21397818)))
# Previously authored synthetic VP/FP fixture bytes, not external ELF/capture.
root=Path(__file__).resolve().parent.parent
vp=struct.unpack('>20I',bytes.fromhex((root/'vp-mov-reference/matrix.hex').read_text()))
fp=bytearray.fromhex((root/'fp-mov-reference/identity.hex').read_text())
if a.mode in ('bad-shader','triangles-bad-shader'):fp[0]^=0x40
vertices=[]
for x,y,c in ((3.5,4.5,0xff0000ff),(10.5,4.5,0x00ff00ff),(3.5,11.5,0x0000ffff),(10.5,11.5,0xffffffff)):
    vertices.extend(struct.unpack('>3I',struct.pack('>3f',x/8-1,1-y/8,-1)));vertices.append(c)
if a.mode.startswith('two') or flip:
    for x,y,c in ((3.5,4.5,0xff00ffff),(7.25 if a.mode in ('two-bad-position','flip-second-fail') else 7.5,4.5,0xffff00ff),(7.5,11.5,0x00ffffff),(10.5,11.5,0x000000ff)):
        vertices.extend(struct.unpack('>3I',struct.pack('>3f',x/8-1,1-y/8,-1)));vertices.append(c)
if tex:
    vp=struct.unpack('>8I',bytes.fromhex((root/'vp-mov-reference/identity.hex').read_text()))
    fp=bytearray.fromhex('9e01 1700 8801 1c9c c800 0001 c800 3fe1')
    if a.mode=='texture-bad-shader':fp[0]^=0x40
if tri:
    vertices=[]
    for x,y,c in ((4,5,0xff8844ff),(54,5,0xff8844ff),(4,44 if a.mode!='triangles-bad-edge' else 55,0xff8844ff),
                  (49,42,0x33bbffff),(5,42,0x33bbffff),(49,13,0x33bbffff if a.mode!='triangles-bad-color' else 0xff0000ff)):
        vertices.extend(struct.unpack('>3I',struct.pack('>3f',x/32-1,1-y/32,-1)));vertices.append(c)
if tex:
    vertices=[]
    for x,y,u,v in ((4,5,0,0),(54,5,1,0),(4,44,0,1 if a.mode=='texture-bad-tie' else 0.875),
                    (49,42,1,1),(5,42,0,1),(49,13,1,1.125 if a.mode=='texture-bad-second-uv' else 0.125)):
        vertices.extend(struct.unpack('>5I',struct.pack('>5f',x/32-1,1-y/32,-1,u,v)))
# Explicit format, state, shader load, local backed surfaces, clear and
# POINTS command. Every packet is copied by actual guest instructions.
fifo=[0x40324,0x01010101,0x40370,0,0x80a00,0x00100000,0x00100000,
      0x80394,0,0x3f800000,
      0x200a20,0x41000000,0x41000000,0x3f000000,0,0x41000000,0xc1000000,0x3f000000,0,
      0x41d90,0x40404040,0x40a74,1,0x40a6c,0x201,
      0x81e9c,0,0,0x500b80,*vp,
      0x41ff0,9,0x41ff4,0x25,0x41ef8,0x20ffff,
      0x441efc,0,0x3f800000,0,0,0,0,0x3f800000,0,0,0,0,0x3f800000,0,0,0,0,0x3f800000,
      0x41740,0x1032,0x41680,0 if a.mode=='alias' else 0x2100,
      0x4174c,0x1044,0x4168c,0x210c,
      0x408e4,0x2001,0x41d60,0x02000440,
      0x40194,0xfeed0000,0x4018c,0xfeed0000,0x801b4,0xfeed0000,0xfeed0000,0x40198,0xfeed0000,
      0x180208,0x04040148,128,0,0x800,0,64,0x4022c,128,
      0x100280,64,64,0,0,0x40220,1,0x402b8,0,
      0x80200,0x00100000,0x00100000,0x41d88,0x1010,
      0x808c0,0x00100000,0x00100000,
      0x41d94,0xf1,0x40100,0,0x41ee0,0x40400000,0x400c1714,0,0,0,
      0x41808,2 if a.mode=='bad-begin' else 1,0x41814,0x04000000 if a.mode=='bad-count' else 0x03ffffff if a.mode=='bad-index-wrap' else 0x03000000]
if tex:
    fifo[fifo.index(0x500b80)]=0x200b80
    fifo[fifo.index(0x41ff0)+1]=3
    fifo[fifo.index(0x41ff4)+1]=0x4001
    fifo[fifo.index(0x41740)+1]=0x1432
    i=fifo.index(0x4174c);fifo[i:i+4]=[0x41744,0x1422,0x41684,0x210c]
    # Canonical 2x2 local linear ARGB8 packet sequence, TEX0 coord ctrl.
    i=fifo.index(0x408e4)
    fifo[i:i]=[0x00081a00,0 if a.mode=='texture-bad-alias' else 0xe000,
               0x0001a429 if a.mode=='texture-bad-format' else 0x0001a529,
               0x00041a10,0xaae4,0x00041a18,0x00020002,0x00041840,0x0010000c,
               0x00041a0c,0x80000000,0x00041a14,0x01012000,0x00041a08,0x00030303,
               0x00040b40,0 if a.mode=='texture-bad-control' else 1]
if tri:
    # Larger disjoint pitched targets; both triangles are emitted by the
    # guest using the ordinary BEGIN/DRAW_ARRAYS/END packets.
    for i,w in enumerate(fifo):
        if w==0x00100000:fifo[i]=0x00400000
        elif w==0x41000000:fifo[i]=0x42000000
        elif w==0xc1000000:fifo[i]=0xc2000000
        elif w==0x04040148:fifo[i]=0x06060148
        elif w==128:fifo[i]=320
        elif w==0x800:fifo[i]=0x6000
        elif w==0x1010:fifo[i]=0x1040
        elif w==0x2100:fifo[i]=0xd100
        elif w==0x210c:fifo[i]=0xd10c
        elif w==0x2001:fifo[i]=0xd001
    fifo[fifo.index(0x41ee0)+1]=0x3f800000
    fifo[-3]=5
    fifo[-1]=0x03000000 if a.mode=='triangles-bad-count' else 0x02000000
if a.mode!='no-end':fifo.extend([0x41808,0])
if a.mode=='after-flip':fifo.extend([0x4feac,0])
if a.mode=='after-draw':fifo.extend([0x41808,1,0x41814,0x03000000,0x41808,0]*2)
if a.mode.startswith('two') or flip:
    # Interim REF is staged, and must roll back if second draw fails.
    if a.mode=='flip-early':fifo.extend([0x4feac,3])
    fifo.extend([0x40050,0xdeadbeef,0,0x41808,1,0x41814,0x03ffffff if a.mode=='two-bad-range' else 0x03000004,0x41808,0])
    if a.mode=='two-flip':fifo.extend([0x4feac,0])
    if a.mode=='two-state':fifo.extend([0x41ee0,0x3f800000])
if tri:
    fifo.extend([0x41808,5,0x41814,0x02000003,0x41808,0])
    if a.mode in ('triangles-bad-tail','texture-bad-tail'):fifo.extend([0x40104,0x1234])
if flip and a.mode!='flip-early':
    fifo.extend([0x4feac,4 if a.mode=='flip-wrong-id' else 3])
    if a.mode=='flip-duplicate':fifo.extend([0x4feac,3])
    if a.mode=='flip-unknown':fifo.extend([0x40104,0x1234])
fifo.extend([0x40050,0x11223344])
# Extra file-backed read-only table; guest copies it, no test host injection.
texels=bytes.fromhex('ffe84848 ff28d780 deadbeef ff4868f0 ffffd250') if tex else b''
data=struct.pack('>'+'I'*len(fifo),*fifo)+bytes(fp)+struct.pack('>'+'I'*len(vertices),*vertices)+texels
assert len(b)==0x1400
b.extend(data)
struct.pack_into('>H',b,56,6)
struct.pack_into('>IIQQQQQQ',b,0x1200+5*56,1,4,0x1400,0x24400,0x24400,len(data),len(data),0x100)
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
def copy_words(src,dst,count):
    # r20 source, r21 destination, r19 counter, r18 word. Simple unrolled
    # loop in the guest; no native memcpy or special host writes.
    imm(20,src)
    if dst is None:add(0x3ab00000) # destination = current r16
    else:
        imm(21,dst);add(0x92ae0008,0x82ae0008) # zero extend 32-bit local EA
    imm(19,count);add(0x7e6903a6)
    add(0x82540000,0x92550000,0x3a940004,0x3ab50004,0x4200fff0)
imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
add(0x81ee0004,0x820f0008);call(1);add(0x3ac30000) # r22 control
if flip:
    args(3,0x4000 if a.mode=='flip-wrong-desc' else 0,128,16,16);call(2);eq(3,0)
    if a.mode!='flip-no-reset':call(3)
copy_words(0x24400+len(fifo)*4,0xc000d000 if tri else 0xc0002000,4)
copy_words(0x24400+len(fifo)*4+16,0xc000d100 if tri else 0xc0002100,len(vertices))
if tex:copy_words(0x24400+len(fifo)*4+16+4*len(vertices),0xc000e000,5)
copy_words(0x24400,None,len(fifo))
add(0x3a300000|len(fifo)*4,0x922f0008,0x7c0004ac)
imm(18,0x1000+len(fifo)*4);add(0x92560000)
add(0x82760004);eq(19,0x1000+len(fifo)*4)
if flip:
    # First query observes queued WAITING, second observes DONE only after
    # explicit actual host headless scanout latch between these imports.
    call(4);eq(3,1);call(4);eq(3,0)
imm(3,0);add(0x48000008)
failed=len(w);imm(3,9);sys(3)
for i in fails:w[i]=0x40820000|((failed-i)*4)
assert len(w)*4<0x500
struct.pack_into('>'+'I'*len(w),b,0x800,*w);a.output.write_bytes(b)
