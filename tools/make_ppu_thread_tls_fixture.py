#!/usr/bin/env python3
"""Original compact CELL_LV2 pair with actual PT_TLS (8 initialized, 8 zero)."""
import argparse,struct
from pathlib import Path
from make_ppu_thread_pair_fixture import image as base_image
def image(mode='normal'):
    b=bytearray(base_image('normal' if mode=='bad-tls' else mode));prog=0x18000;data=0x23000
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    b.extend(bytes(5*56));b[0xb00:0xb00+4*56]=b[64:64+4*56]
    put(32,'Q',0xb00);put(56,'H',5);put(24,'Q',data+0x48)
    put(0x348,'IIQQ',prog,0x1354,0x1234,0)
    put(0xb00+4*56,'IIQQQQQQ',7,4,0x350,data+0x50,data+0x50,8,16 if mode!='bad-tls' else 4,8)
    # Main begins with real r13-based load/store; initial TLS word 0x1234
    # then write 0x1111 (parent), while worker sees original and writes 0x2222.
    # Rebuild main code with compact start and explicit private TLS assertions.
    w=[];fails=[]
    def add(*v):w.extend(v)
    def imm(r,n):
        if 0<=n<=32767:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
    def eq(r,n):add(0x2c200000|r<<16|(n&65535));fails.append(len(w));add(0)
    def sc(n):imm(11,n);add(0x44000002)
    # r13-biased TLS data uses DS displacements -0x7000 and -0x6ff8.
    add(0xe90d9000);eq(8,0x1234);add(0xe90d9008);eq(8,0)
    imm(8,0x1111);add(0xf90d9000);imm(8,0x3333);add(0xf90d9008)
    imm(15,data)
    imm(3,data+0x20);imm(4,data+0x38 if mode!='bad-descriptor' else data+0x30)
    imm(5,0x42);imm(6,1500);imm(7,4096);imm(8,1 if mode!='detached' else 0);imm(9,data+0x40)
    add(0x48000001|((0x100-4*len(w))&0x03fffffc));eq(3,0)
    add(0xe86f0020);imm(4,data+0x28);sc(44);eq(3,0)
    add(0xe90f0028);eq(8,0x47);add(0xe90f0030);eq(8,0x2222)
    add(0xe90d9000);eq(8,0x1111);add(0xe90d9008);eq(8,0x3333);eq(2,0x1354)
    imm(3,0);add(0x48000008)
    fail=len(w);imm(3,7);sc(3)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    assert len(w)*4<=0x100
    put(0x800,f'{len(w)}I',*w)
    # Worker copies pristine TLS image, then independently changes initialized
    # data and BSS, exercising the 4 KiB guest stack before raw exit.
    w=[0xf821ffc1,0xf8610010,0xe8610010,0x38630005]
    w += [0xe90d9000,0x2c280000|0x1234,0x40820000,0xe90d9008,0x2c280000,0x40820000]
    fail_indices=(6,9)
    w += [0x39002222,0xf90d9000,0x39004444,0xf90d9008,0x3de00002,0x61ef3000,0xe90d9000,0xf90f0030,0x38210040]
    w += [0x60000000]*32
    w += [0x39600029,0x44000002] if mode!='worker-fault' else [0]
    fault=len(w);w += [0]
    for i in fail_indices:w[i]=0x40820000|((fault-i)*4)
    put(0x980,f'{len(w)}I',*w)
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('normal','bad-descriptor','detached','worker-fault','bad-tls'),default='normal');a=p.parse_args();a.output.write_bytes(image(a.mode))
