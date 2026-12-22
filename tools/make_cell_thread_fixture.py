#!/usr/bin/env python3
"""Original compact CELL_LV2 guest: call a real import to initialize its own TLS."""
import argparse
from pathlib import Path
import struct
from make_runtime_import_fixture import image as runtime_image

PH = 0xc00
TLS_PH = PH + 4*56
ARENA = 0x1fd1000


def image(case='normal'):
    data=bytearray(runtime_image()); data.extend(bytes(PH+6*56-len(data)))
    def put(off, fmt, *values):struct.pack_into('>'+fmt,data,off,*values)
    def header(i,*fields):put(PH+56*i,'IIQQQQQQ',*fields)
    data[PH:PH+4*56]=data[64:64+4*56]; put(32,'Q',PH);put(56,'H',5)
    # The descriptor consists of exactly two u32 words; the following eight
    # bytes have no descriptor meaning. No hand-coded linkage from TLS to r13.
    put(24,'Q',0x23010);put(0x310,'4I',0x18000,0x1354,0xffffffff,0xefefefef)
    put(PH+56+32,'Q',0x40);put(0x320,'3I',0x1357,0x12345678,0x87654321)
    header(4,7,4,0x320,0x23020,0x23020,0 if case=='zero-only' else 4,12,16)
    put(0x1d8,'I',0x744680a2)
    words=[]; failures=[]
    def cmp(reg,val):
        words.append(0x2c200000 | reg<<16 | val); failures.append(len(words));words.append(0)
    def mr(dst,src):words.append((31<<26)|(src<<21)|(dst<<16)|(src<<11)|(444<<1))
    def addr(reg,address):
        words.extend([0x3c000000 | reg<<21 | address>>16,
                      0x60000000 | reg<<21 | reg<<16 | address&0xffff])
    def d(op,rt,ra,di):words.append((op<<26)|(rt<<21)|(ra<<16)|(di&0xffff))
    def call():words.append(0x48000001 | ((0x100-len(words)*4)&0x03fffffc))
    cmp(2,0x1354);cmp(13,0); addr(1,0x23f00) # caller provides its own guest stack
    # Poison the fixture's fixed instance storage. The zeros after the call
    # must come from the runtime, NOT freshly allocated host memory.
    addr(18,ARENA); d(14,19,0,-1); d(36,19,18,0);d(36,19,18,4); d(36,19,18,8)
    mr(3,7);mr(4,8);mr(5,9);mr(6,10)
    if case=='bad-args':d(14,6,6,4)
    call()
    if case=='repeat':
        d(14,3,0,1);addr(4,0x23020);d(14,5,0,4);d(14,6,0,12);call()
    d(32,6,13,-0x7000);cmp(6,0 if case=='zero-only' else 0x1357);d(32,6,13,-0x6ffc);cmp(6,0);d(32,6,13,-0x6ff8);cmp(6,0)
    # Write both portions of the instance; the template must be wholly separate.
    d(14,6,0,5);d(36,6,13,-0x7000);d(36,6,13,-0x6ffc);d(32,6,13,-0x6ffc);cmp(6,5)
    addr(8,0x23020);d(32,6,8,0);cmp(6,0x1357);d(32,6,8,4);addr(20,0x12345678)
    words.append((31<<26)|(6<<21)|(6<<16)|(20<<11)|(316<<1));cmp(6,0)
    words.extend([0x38600000,0x48000008]);fail=len(words)
    words.extend([0x38600009,0x39600003,0x44000002]);assert len(words)*4<=0x100
    for i in failures:words[i]=0x40820000|((fail-i)*4)
    put(0x800,f'{len(words)}I',*words)
    return bytes(data)

def v4_image():
    # Author's two-module sample. Do not copy any part of the external basic ELF.
    blob=bytearray(image())
    def put(at,fmt,*args): struct.pack_into('>'+fmt,blob,at,*args)
    put(PH+32,'QQ',0x240,0x240)  # all 64 parameter bytes file-backed, last byte on boundary
    put(PH+2*56+32,'QQ',64,64)
    put(0x500+6*64+32,'Q',64)    # same size in the section view for read-only inspection
    put(0x200,'4I',64,0x1b434cec,4,0x00475001)
    # The former v2 block and padding already have the baseline ABI/no extensions.
    return bytes(blob)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.add_argument('--case',choices=('normal','repeat','bad-args','zero-only'),default='normal')
    p.add_argument('--prx-v4',action='store_true');a=p.parse_args()
    if a.prx_v4 and a.case!='normal':p.error('--prx-v4 requires --case normal')
    a.output.write_bytes(v4_image() if a.prx_v4 else image(a.case))
