#!/usr/bin/env python3
"""Owned actual two-PPU ELF: event flag wait ownership, wake, cancel, timeout."""
import struct
from make_lv2_thread_pair_fixture import image as thread_image
MODES=('wake','cancel','timeout','deadlock','single','dual','reverse','reverse-fault','bad-output','dual-timeout','dual-alias','cancel-alias','and-clear-all','immediate','exit-reap')
def image(mode='wake'):
    assert mode in MODES
    b=bytearray(thread_image());old_ph=0xd00;new_ph=0x1500;prog=0x18000;data=0x23000
    headers=bytes(b[old_ph:old_ph+5*56]);b.extend(bytes(new_ph+len(headers)-len(b)));b[old_ph:new_ph]=bytes(new_ph-old_ph);b[new_ph:new_ph+len(headers)]=headers
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(32,'Q',new_ph);put(new_ph+3*56+32,'QQ',0xd00,0xd00)
    put(0x500+64+16,'QQQ',prog,0x800,0xd00)
    put(new_ph+56+32,'Q',0xd0)
    # Private object attributes, actual dirty outputs and handshake.
    put(0x370,'IIQIIQ',2,0x200,0,0,0x10000 if mode=='single' else 0x20000,0x50414952464c4147)
    put(0x390,'IIQQIIQQ',0xdeadbeef,0,0x1122334455667788,0x8877665544332211,
        0xdeadbeef,0xfacefeed,0x9988776655443322,0x1122112211221122)
    # Replace the main/worker preludes' final unconditional branch into
    # their original body; actual TLS and identity imports remain untouched.
    def branch(origin,target,link=False):return 0x48000000|((target-origin)&0x03fffffc)|int(link)
    for start,old,new in ((0x380,0,0x500),(0x400,0x180,0x900)):
        matches=[i for i in range(start,start+0x80,4) if struct.unpack_from('>I',b,0x800+i)[0]==branch(i,old)]
        assert len(matches)==1
        put(0x800+matches[0],'I',branch(matches[0],new))
    class Code:
        def __init__(self,start):self.start=start;self.w=[];self.fail=[]
        def add(self,*v):self.w.extend(v)
        def imm(self,r,n):
            if -32768<=n<=32767:self.add(0x38000000|r<<21|(n&65535))
            else:self.add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
        def cmp(self,r,v):
            if -32768<=v<=32767:self.add(0x2c200000|r<<16|(v&65535))
            else:
                self.imm(9,v);self.add(0x7c000278|r<<21|r<<16|9<<11,0x2c200000|r<<16)
            self.fail.append(len(self.w));self.add(0)
        def ld(self,r,off):self.add(0xe8000000|r<<21|15<<16|off)
        def lwz(self,r,off):self.add(0x80000000|r<<21|15<<16|off)
        def st(self,r,off):self.add(0xf8000000|r<<21|15<<16|off)
        def stw(self,r,off):self.add(0x90000000|r<<21|15<<16|off)
        def call(self,target):self.add(branch(self.start+len(self.w)*4,target,True))
        def sc(self,n):self.imm(11,n);self.add(0x44000002)
        def flag(self):self.lwz(3,0x90)
        def wait(self,mode,timeout,result=0x98,mask=2):
            self.flag();self.imm(4,mask);self.imm(5,mode);self.imm(6,data+result if result else 0);self.imm(7,timeout);self.sc(85)
        def expect_word(self,off,value):self.lwz(8,off);self.cmp(8,value)
        def expect_dword(self,off,value):self.ld(8,off);self.cmp(8,value)
        def handshake(self):
            self.imm(8,1);self.stw(8,0x94)
        def wait_handshake(self):
            loop=len(self.w);self.lwz(8,0x94);self.add(0x2c280001);self.add(0x40820000|((loop-len(self.w))*4&65535))
            self.add(*([0x60000000]*20)) # allow the other actual sc to retire
        def create(self):
            self.imm(3,data+0x20);self.imm(4,data+0x38);self.imm(5,0x42);self.imm(6,1500);self.imm(7,4096);self.imm(8,1);self.imm(9,data+0x40);self.call(0x100);self.cmp(3,0)
        def join(self):
            self.ld(3,0x20);self.imm(4,data+0x28);self.sc(44);self.cmp(3,0);self.expect_dword(0x28,0x47)
        def finish(self):
            fail=len(self.w);self.add(0)
            for i in self.fail:self.w[i]=0x40820000|((fail-i)*4)
            assert len(self.w)*4<0x400
            put(0x800+self.start,f'{len(self.w)}I',*self.w)
    m=Code(0x500);m.imm(15,data)
    m.imm(3,data+0x90);m.imm(4,data+0x70);m.imm(5,4);m.sc(82);m.cmp(3,0)
    if mode=='immediate':
        for mask,kind,rc,pattern in ((2,2,0x8001000a,0),(4,1,0,4),(2,0,0x80010002,0)):
            m.flag();m.imm(4,mask);m.imm(5,kind);m.imm(6,data+0xb0);m.sc(86);m.cmp(3,rc);m.expect_dword(0xb0,pattern)
    m.create()
    if mode.startswith('reverse'):
        m.handshake();m.wait(0x12,0,0xb0);m.cmp(3,0);m.expect_dword(0xb0,6)
    else:
        m.wait_handshake()
    if mode in ('wake','single','immediate','exit-reap'):
        m.flag();m.sc(83);m.cmp(3,0x8001000a)
        if mode=='single':
            m.wait(2,0,0xb0);m.cmp(3,0x80010009);m.expect_dword(0xb0,0)
        m.flag();m.imm(4,8);m.sc(87);m.cmp(3,0) # unrelated bits cannot awaken waiter
        m.flag();m.imm(4,2);m.sc(87);m.cmp(3,0)
    if mode=='and-clear-all':
        m.flag();m.imm(4,2);m.sc(87);m.cmp(3,0)
    if mode=='cancel-alias':
        m.flag();m.imm(4,data+0x98);m.sc(132)
    if mode=='dual-alias':
        m.wait(2,3,0x98)
    if mode=='cancel':
        m.flag();m.imm(4,8);m.sc(87);m.cmp(3,0)
        m.flag();m.imm(4,8);m.sc(118);m.cmp(3,0)
        m.flag();m.imm(4,data+0xa9);m.sc(132);m.cmp(3,0x8001000d)
        m.flag();m.imm(4,data+0xa8);m.sc(132);m.cmp(3,0);m.expect_word(0xa8,1)
        m.flag();m.imm(4,data+0xa8);m.sc(132);m.cmp(3,0);m.expect_word(0xa8,0)
    if mode=='timeout':
        m.flag();m.imm(4,8);m.sc(87);m.cmp(3,0)
    if mode in ('dual','dual-timeout'):
        m.wait(0x2,3 if mode=='dual' else 7,0xb0);m.cmp(3,0x8001000b);m.expect_dword(0xb0,4)
        if mode=='dual':
            m.flag();m.imm(4,data+0xa8);m.sc(132);m.cmp(3,0);m.expect_word(0xa8,1)
    m.join()
    m.flag();m.imm(4,data+0xb8);m.sc(139);m.cmp(3,0)
    m.expect_dword(0xb8,12 if mode in ('wake','single','immediate','exit-reap') else 0 if mode=='and-clear-all' else 8 if mode=='cancel' else 12 if mode=='timeout' else 4)
    if mode!='exit-reap':m.flag();m.sc(83);m.cmp(3,0)
    m.imm(3,0);m.sc(3);m.finish()
    w=Code(0x900);w.imm(15,data)
    if mode.startswith('reverse'):
        w.wait_handshake()
        if mode=='reverse-fault':w.add(0)
        else:
            w.flag();w.imm(4,2);w.sc(87);w.cmp(3,0)
    else:
        w.handshake()
        w.wait(0x21 if mode=='and-clear-all' else 0x12,7 if mode in ('timeout','dual','dual-timeout','dual-alias') else 0,0x99 if mode=='bad-output' else 0x98,6 if mode=='and-clear-all' else 2)
        w.st(3,0xa0)
        expect={'cancel':0x80010013,'dual':0x80010013,'timeout':0x8001000b,'dual-timeout':0x8001000b,'bad-output':0x8001000d}.get(mode,0)
        w.cmp(3,expect)
        if mode!='bad-output':w.expect_dword(0x98,14 if mode in ('wake','single','immediate','exit-reap') else 6 if mode=='and-clear-all' else 8 if mode=='cancel' else 12 if mode=='timeout' else 4)
    w.imm(3,0x47);w.sc(41);w.finish()
    return bytes(b)

def main():
    import argparse
    from pathlib import Path
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path)
    p.add_argument("--mode",choices=MODES,default="wake")
    a=p.parse_args()
    a.output.write_bytes(image(a.mode))

if __name__=="__main__":
    main()
