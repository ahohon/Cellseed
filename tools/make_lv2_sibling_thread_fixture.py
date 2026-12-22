#!/usr/bin/env python3
"""Owned actual main -> master -> two sibling joinable 4KiB PPU ELF."""
import argparse,struct
from pathlib import Path
from make_lv2_nested_thread_fixture import image as nested_image
MODES=('second-first','first-first','sibling-fault','bad-priority','bad-descriptor','detached','third-sibling','foreign-join','parent-early-exit','join-other-output','sibling-foreign-join','stack-fault','flag-wake','mutex-transfer')
def image(mode='second-first'):
    assert mode in MODES
    b=bytearray(nested_image('normal'));old_ph=0x1d00;ph=0x2100;prog=0x18000;data=0x23000
    headers=bytes(b[old_ph:old_ph+5*56]);b.extend(bytes(ph+len(headers)-len(b)));b[old_ph:ph]=bytes(ph-old_ph);b[ph:ph+len(headers)]=headers
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(32,'Q',ph);put(ph+3*56+32,'QQ',0x1900,0x1900);put(0x500+64+16,'QQQ',prog,0x800,0x1900)
    put(ph+56+32,'Q',0xe8)
    put(0x3b8,'II',prog+0x1100,0x4680);b[0x3c0:0x3c8]=b'sibling\0'
    put(0x3c8,'QQQ',0,0x1234432112344321,0x8877665544332211)
    put(0x3e0,'Q',0xdeadbeefcafef00d)
    # First child identity and priority remain at +0x90 and +0xb0.
    # Second child ID write uses +0xa0; identity +0xa8, priority +0xb4.
    if mode=='mutex-transfer':
        put(0x16c+6,'H',5);put(0x1dc,'IIII',0x2f85c0ef,0x1573dc3f,0x1bc200f4,0xc3476d0c)
        put(0x30c,'IIII',prog+0x1500,prog+0x1540,prog+0x1580,prog+0x15c0)
        put(0x500+5*64+32,'Q',28);put(0x500+4*64+32,'Q',28)
        for i,slot in enumerate((0x300c,0x3010,0x3014,0x3018)):
            words=[0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,0x3d600002,0x816b0000|slot,0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020]
            put(0x1d00+0x40*i,f'{len(words)}I',*words)
    def branch(origin,target,link=False):return 0x48000000|((target-origin)&0x03fffffc)|int(link)
    def mr(dst,src):return (31<<26)|(src<<21)|(dst<<16)|(src<<11)|(444<<1)
    class Code:
        def __init__(self,start):self.start=start;self.w=[];self.fail=[]
        def add(self,*v):self.w.extend(v)
        def imm(self,r,n):
            if -32768<=n<=32767:self.add(0x38000000|r<<21|(n&65535))
            else:self.add(0x3c000000|r<<21|((n>>16)&65535),0x60000000|r<<21|r<<16|(n&65535))
        def cmp(self,r,v):
            if -32768<=v<=32767:self.add(0x2c200000|r<<16|(v&65535))
            else:self.imm(9,v);self.add(0x7c000278|r<<21|r<<16|9<<11,0x2c200000|r<<16)
            self.fail.append(len(self.w));self.add(0)
        def ld(self,r,off,ra=15):self.add(0xe8000000|r<<21|ra<<16|(off&0xfffc))
        def lwz(self,r,off,ra=15):self.add(0x80000000|r<<21|ra<<16|(off&65535))
        def st(self,r,off,ra=15):self.add(0xf8000000|r<<21|ra<<16|(off&0xfffc))
        def stw(self,r,off):self.add(0x90000000|r<<21|15<<16|(off&65535))
        def call(self,target):self.add(branch(self.start+len(self.w)*4,target,True))
        def sc(self,n):self.imm(11,n);self.add(0x44000002)
        def expect(self,off,value,ra=15):self.ld(8,off,ra);self.cmp(8,value)
        def tls(self,a,b):self.expect(-0x7000,a,13);self.expect(-0x6ff8,b,13)
        def set_tls(self,a,b):
            self.imm(8,a);self.st(8,-0x7000,13);self.imm(8,b);self.st(8,-0x6ff8,13)
        def spawn(self,child,out=None,desc=None,priority=None,flags=1):
            # child 0: master; 1: first nested; 2: second nested
            d=(0x38,0x80,0xb8)[child];o=(0x20,0x70,0xa0)[child]
            self.imm(3,data+(out if out is not None else o));self.imm(4,data+(desc if desc is not None else d))
            self.imm(5,(0x42,0x50,0x60)[child]);self.imm(6,priority if priority is not None else (1501 if child==2 else 1500))
            self.imm(7,4096);self.imm(8,flags);self.imm(9,data+(0x40,0x88,0xc0)[child]);self.call(0x100);self.cmp(3,0)
        def join(self,child,bad_output=False):
            off=0x70 if child==1 else 0xa0;result=0x20 if child==1 else 0x28
            self.ld(3,off)
            if bad_output:self.imm(4,0xd0112008) # first sibling's private stack
            else:self.add(0x38810000|result)
            self.sc(44);self.cmp(3,0);self.expect(result,0x55 if child==1 else 0x65,1)
            self.ld(8,result,1);self.st(8,0x78 if child==1 else 0xd0)
        def flag_create(self):
            self.imm(8,2);self.stw(8,0x100);self.imm(8,0x200);self.stw(8,0x104);self.imm(8,0x20000);self.stw(8,0x114)
            self.imm(3,data+0x120);self.imm(4,data+0x100);self.imm(5,0);self.sc(82);self.cmp(3,0)
        def flag_wait(self):
            self.lwz(3,0x120);self.imm(4,1);self.imm(5,0x12);self.add(0x38c10038);self.imm(7,0);self.sc(85);self.cmp(3,0)
        def flag_destroy(self):
            self.lwz(3,0x120);self.sc(83);self.cmp(3,0)
        def mutex(self,op,arg=0):
            self.imm(3,data+0x100);self.imm(4,arg);self.call(0x1500+0x40*op);self.cmp(3,0)
        def owner(self,tid,waiters):
            self.lwz(8,0x100);self.cmp(8,tid);self.lwz(8,0x104);self.cmp(8,waiters)
        def finish(self):
            fail=len(self.w);self.add(0)
            for i in self.fail:self.w[i]=0x40820000|((fail-i)*4)
            assert len(self.w)*4<0x400,(mode,len(self.w))
            put(0x800+self.start,f'{len(self.w)}I',*self.w)
    m=Code(0x500);m.imm(15,data)
    m.tls(0x1234,0);m.set_tls(0x1111,0x3333);m.spawn(0)
    if mode=='foreign-join':
        m.imm(9,0x1000004);loop=len(m.w);m.lwz(8,0xa4);m.add(0x7c084800,0x40820000|((loop-len(m.w)-1)*4&65535))
        m.ld(3,0xa0);m.imm(4,data+0x28);m.sc(44)
    else:
        m.ld(3,0x20);m.imm(4,data+0x28);m.sc(44);m.cmp(3,0);m.expect(0x28,0x47)
        m.expect(0x78,0x55);m.expect(0xd0,0x65);m.expect(0x98,0x5555);m.expect(0xc8,0x7777)
        m.tls(0x1111,0x3333);m.imm(3,0);m.sc(3)
    m.finish()
    w=Code(0x900);w.imm(15,data);w.cmp(3,0x42);w.cmp(2,0x2468);w.tls(0x1234,0);w.set_tls(0x2222,0x4444)
    w.add(0xf821ff81);w.imm(8,0x1234);w.st(8,0x20,1);w.imm(8,0x4321);w.st(8,0x28,1)
    if mode=='flag-wake':
        w.imm(8,0x9876);w.st(8,0x38,1);w.flag_create()
    if mode=='mutex-transfer':
        w.imm(8,2);w.stw(8,0x118);w.imm(8,0x20);w.stw(8,0x11c)
        w.mutex(0,data+0x118);w.mutex(1);w.owner(0x1000002,0)
    w.spawn(1)
    w.spawn(2,desc=0xc8 if mode=='bad-descriptor' else None,priority=1500 if mode=='bad-priority' else None,flags=0 if mode=='detached' else 1)
    if mode=='parent-early-exit':
        w.imm(3,0x47);w.sc(41)
    elif mode=='third-sibling':
        w.spawn(2,out=0xe0,priority=1502)
    elif mode=='join-other-output':
        w.join(2,bad_output=True)
    else:
        if mode=='flag-wake':w.flag_wait();w.expect(0x38,1,1)
        if mode=='mutex-transfer':
            loop=len(w.w);w.lwz(8,0x128);w.add(0x2c280001);w.add(0x40820000|((loop-len(w.w))*4&65535))
            w.add(*([0x60000000]*40));w.owner(0x1000002,1);w.mutex(2)
        if mode=='first-first':w.join(1);w.join(2)
        else:w.join(2);w.join(1)
        w.tls(0x2222,0x4444);w.expect(0x98,0x5555);w.expect(0xc8,0x7777)
        if mode=='flag-wake':w.flag_destroy()
        if mode=='mutex-transfer':w.mutex(3)
        w.add(0x38210080,mr(3,14),0x38630005);w.sc(41)
    w.finish()
    # Existing first nested entry in the base fixture executes its own
    # actual identity/priority/TLS/exit. Second sibling has separate code.
    s=Code(0x1100);s.imm(15,data);s.cmp(3,0x60);s.cmp(2,0x4680);s.add(mr(14,3))
    s.tls(0x1234,0);s.set_tls(0x7777,0x8888)
    s.imm(3,data+0xa8);s.call(0x340);s.cmp(3,0);s.expect(0xa8,0x1000004)
    s.ld(3,0xa8);s.imm(4,data+0xb4);s.sc(48);s.cmp(3,0);s.lwz(8,0xb4);s.cmp(8,1501)
    s.add(0xf821ffc1);s.st(14,0x10,1);s.expect(0x10,0x60,1);s.add(0x38210040)
    s.imm(8,0x7777);s.st(8,0xc8)
    if mode=='flag-wake':
        s.lwz(3,0x120);s.imm(4,1);s.sc(87);s.cmp(3,0)
    if mode=='mutex-transfer':
        s.imm(8,1);s.stw(8,0x128);s.mutex(1);s.owner(0x1000004,0);s.mutex(2)
    if mode=='sibling-foreign-join':
        s.ld(3,0x70);s.imm(4,data+0xd8);s.sc(44)
    elif mode=='stack-fault':
        s.imm(12,0xd0121ffc);s.st(8,0,12)
    else:
        s.add(*([0x60000000]*55))
        if mode=='sibling-fault':s.add(0)
        else:s.add(mr(3,14),0x38630005);s.sc(41)
    s.finish();return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='second-first')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
