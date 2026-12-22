#!/usr/bin/env python3
"""Owned actual main -> master -> three sibling joinable 4KiB PPUs."""
import argparse,struct
from pathlib import Path
from make_lv2_sibling_thread_fixture import image as sibling_image
MODES=('third-first','first-first','third-fault','bad-priority','bad-descriptor','detached','fourth-sibling','foreign-join','parent-early-exit','join-other-output','third-foreign-join','stack-fault','flag-wake','mutex-transfer','timer-sleep','timer-zero','timer-limit','timer-order','timer-same','main-sleep')
def image(mode='third-first'):
    assert mode in MODES
    b=bytearray(sibling_image('second-first'));old_ph=0x2100;ph=0x2900;prog=0x18000;data=0x23000
    headers=bytes(b[old_ph:old_ph+5*56]);b.extend(bytes(ph+len(headers)-len(b)));b[old_ph:ph]=bytes(ph-old_ph);b[ph:ph+len(headers)]=headers
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(32,'Q',ph);put(ph+3*56+32,'QQ',0x2100,0x2100);put(0x500+64+16,'QQQ',prog,0x800,0x2100)
    put(ph+56+32,'Q',0x100)
    put(0x3e8,'II',prog+0x1900,0x5790);b[0x3f0:0x3f8]=b'third\0\0\0'
    put(0x3f8,'Q',0x1122334455667788)
    if mode=='mutex-transfer':
        put(0x16c+6,'H',5);put(0x1dc,'IIII',0x2f85c0ef,0x1573dc3f,0x1bc200f4,0xc3476d0c)
        put(0x30c,'IIII',prog+0x1d00,prog+0x1d40,prog+0x1d80,prog+0x1dc0)
        put(0x500+5*64+32,'Q',28);put(0x500+4*64+32,'Q',28)
        for i,slot in enumerate((0x300c,0x3010,0x3014,0x3018)):
            words=[0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,0x3d600002,0x816b0000|slot,0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020]
            put(0x2500+0x40*i,f'{len(words)}I',*words)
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
            # child 0: master; 1,2,3: actual siblings
            d=(0x38,0x80,0xb8,0xe8)[child];o=(0x20,0x70,0xa0,0xf8)[child]
            self.imm(3,data+(out if out is not None else o));self.imm(4,data+(desc if desc is not None else d))
            self.imm(5,(0x42,0x50,0x60,0x70)[child]);self.imm(6,priority if priority is not None else max(1500,1499+child))
            self.imm(7,4096);self.imm(8,flags);self.imm(9,data+(0x40,0x88,0xc0,0xf0)[child]);self.call(0x100);self.cmp(3,0)
        def join(self,child,bad_output=False):
            off=(0,0x70,0xa0,0xf8)[child];result=(0,0x20,0x28,0x30)[child]
            self.ld(3,off)
            if bad_output:self.imm(4,0xd0122008)
            else:self.add(0x38810000|result)
            self.sc(44);self.cmp(3,0);self.expect(result,(0,0x55,0x65,0x75)[child],1)
            self.ld(8,result,1);self.st(8,(0,0x78,0xd0,0x118)[child])
        def flag_create(self):
            self.imm(8,2);self.stw(8,0x140);self.imm(8,0x200);self.stw(8,0x144);self.imm(8,0x20000);self.stw(8,0x154)
            self.imm(3,data+0x160);self.imm(4,data+0x140);self.imm(5,0);self.sc(82);self.cmp(3,0)
        def flag_wait(self):
            self.lwz(3,0x160);self.imm(4,1);self.imm(5,0x12);self.add(0x38c10038);self.imm(7,0);self.sc(85);self.cmp(3,0)
        def flag_destroy(self):
            self.lwz(3,0x160);self.sc(83);self.cmp(3,0)
        def mutex(self,op,arg=0):
            self.imm(3,data+0x140);self.imm(4,arg);self.call(0x1d00+0x40*op);self.cmp(3,0)
        def owner(self,tid,waiters):
            self.lwz(8,0x140);self.cmp(8,tid);self.lwz(8,0x144);self.cmp(8,waiters)
        def finish(self):
            fail=len(self.w);self.add(0)
            for i in self.fail:self.w[i]=0x40820000|((fail-i)*4)
            assert len(self.w)*4<0x400,(mode,len(self.w))
            put(0x800+self.start,f'{len(self.w)}I',*self.w)
    m=Code(0x500);m.imm(15,data)
    m.tls(0x1234,0);m.set_tls(0x1111,0x3333);m.spawn(0)
    if mode=='main-sleep':m.imm(3,1);m.sc(142);m.cmp(3,0)
    if mode=='foreign-join':
        m.imm(9,0x1000005);loop=len(m.w);m.lwz(8,0xfc);m.add(0x7c084800,0x40820000|((loop-len(m.w)-1)*4&65535))
        m.ld(3,0xf8);m.imm(4,data+0x28);m.sc(44)
    else:
        m.ld(3,0x20);m.imm(4,data+0x28);m.sc(44);m.cmp(3,0);m.expect(0x28,0x47)
        m.expect(0x78,0x55);m.expect(0xd0,0x65);m.expect(0x118,0x75)
        m.expect(0x98,0x5555);m.expect(0xc8,0x7777);m.expect(0x110,0x9999)
        m.tls(0x1111,0x3333);m.imm(3,0);m.sc(3)
    m.finish()
    w=Code(0x900);w.imm(15,data);w.cmp(3,0x42);w.cmp(2,0x2468);w.tls(0x1234,0);w.set_tls(0x2222,0x4444)
    w.add(0xf821ff81);w.imm(8,0x1234);w.st(8,0x20,1);w.imm(8,0x4321);w.st(8,0x28,1);w.imm(8,0x6789);w.st(8,0x30,1)
    w.imm(8,0x8888);w.st(8,0x118);w.imm(8,0x9999);w.st(8,0x120)
    if mode=='flag-wake':
        w.imm(8,0x9876);w.st(8,0x38,1);w.flag_create()
    if mode=='mutex-transfer':
        w.imm(8,2);w.stw(8,0x158);w.imm(8,0x20);w.stw(8,0x15c)
        w.mutex(0,data+0x158);w.mutex(1);w.owner(0x1000002,0)
    w.spawn(1);w.spawn(2)
    w.spawn(3,desc=0x110 if mode=='bad-descriptor' else None,priority=1501 if mode=='bad-priority' else None,flags=0 if mode=='detached' else 1)
    if mode=='parent-early-exit':
        w.imm(3,0x47);w.sc(41)
    elif mode=='fourth-sibling':
        w.spawn(3,out=0x120,priority=1503)
    elif mode=='join-other-output':
        w.join(3,bad_output=True)
    else:
        if mode=='flag-wake':w.flag_wait();w.expect(0x38,1,1)
        if mode=='mutex-transfer':
            loop=len(w.w);w.lwz(8,0x168);w.add(0x2c280001);w.add(0x40820000|((loop-len(w.w))*4&65535))
            w.add(*([0x60000000]*40));w.owner(0x1000002,1);w.mutex(2)
        if mode=='first-first':w.join(1);w.join(2);w.join(3)
        else:w.join(3);w.join(2);w.join(1)
        w.tls(0x2222,0x4444);w.expect(0x98,0x5555);w.expect(0xc8,0x7777);w.expect(0x110,0x9999)
        if mode=='flag-wake':w.flag_destroy()
        if mode=='mutex-transfer':w.mutex(3)
        w.add(0x38210080,mr(3,14),0x38630005);w.sc(41)
    w.finish()
    t=Code(0x1900);t.imm(15,data);t.cmp(3,0x70);t.cmp(2,0x5790);t.add(mr(14,3))
    t.tls(0x1234,0);t.set_tls(0x9999,0xaaaa)
    t.imm(3,data+0x100);t.call(0x340);t.cmp(3,0);t.expect(0x100,0x1000005)
    t.ld(3,0x100);t.imm(4,data+0x108);t.sc(48);t.cmp(3,0);t.lwz(8,0x108);t.cmp(8,1502)
    t.add(0xf821ffc1);t.st(14,0x10,1);t.expect(0x10,0x70,1);t.add(0x38210040)
    t.imm(8,0x9999);t.st(8,0x110)
    if mode.startswith('timer-'):
        t.imm(3,0 if mode=='timer-zero' else 1001 if mode=='timer-limit' else 1);t.sc(142);t.cmp(3,0)
    if mode=='flag-wake':
        t.lwz(3,0x160);t.imm(4,1);t.sc(87);t.cmp(3,0)
    if mode=='mutex-transfer':
        t.imm(8,1);t.stw(8,0x168);t.mutex(1);t.owner(0x1000005,0);t.mutex(2)
    if mode=='third-foreign-join':
        t.ld(3,0x70);t.imm(4,data+0x120);t.sc(44)
    elif mode=='stack-fault':
        t.imm(12,0xd0131ffc);t.st(8,0,12)
    else:
        t.add(*([0x60000000]*70))
        if mode=='third-fault':t.add(0)
        else:t.add(mr(3,14),0x38630005);t.sc(41)
    t.finish()
    if mode in ('timer-order','timer-same'):
        # Replace part of the first child's authored NOP delay with an
        # actual raw142 call and a guest assertion on the return status.
        at=b.find(bytes.fromhex('60000000')*40,0x1500,0x1900);assert at!=-1
        sec=2 if mode=='timer-order' else 1
        fault=at+40*4+4*4;branch_at=at+16
        put(at,'5I',0x38600000|sec,0x3960008e,0x44000002,0x2c230000,0x40820000|((fault-branch_at)&65535))
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='third-first')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
