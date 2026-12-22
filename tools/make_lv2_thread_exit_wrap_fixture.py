#!/usr/bin/env python3
"""Owned actual callback-free thread exit wrappers, TLS release and target joins."""
import argparse,struct
from pathlib import Path
from make_lv2_fifth_sibling_fixture import image as fifth_image
MODES=('all-wrapper','reverse-wrapper','mixed-raw','wide-value','bad-tp','parent-early','main-wrapper','registration-refused','private-wait','mutex-owner','tls-after-exit')
def image(mode='all-wrapper'):
    assert mode in MODES
    b=bytearray(fifth_image());prog=0x18000;data=0x23000
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    # Extend actual second sysPrxForUser import record, not host shortcuts.
    nids=[0xaff080a4]
    if mode=='registration-refused':nids.append(0x3dd4a957)
    if mode=='mutex-owner':nids.extend((0x2f85c0ef,0x1573dc3f))
    put(0x16c+6,'H',1+len(nids));put(0x1dc,'I'*len(nids),*nids)
    for i,nid in enumerate(nids):
        addr=0x2900+0x40*i;slot=0x300c+4*i
        put(0x30c+4*i,'I',prog+addr)
        words=[0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,0x3d600002,0x816b0000|slot,0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020]
        put(0x800+addr,'I'*len(words),*words)
    if mode=='mutex-owner':
        put(0x500+5*64+32,'Q',24);put(0x500+4*64+32,'Q',24)
    elif mode=='registration-refused':
        put(0x500+5*64+32,'Q',20);put(0x500+4*64+32,'Q',20)
    else:
        put(0x500+5*64+32,'Q',16);put(0x500+4*64+32,'Q',16)
    timed=False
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
            # child 0: master; 1..5: actual siblings
            d=(0x38,0x80,0xb8,0xe8,0x180,0x1b0)[child];o=(0x20,0x70,0xa0,0xf8,0x188,0x1b8)[child]
            self.imm(3,data+(out if out is not None else o));self.imm(4,data+(desc if desc is not None else d))
            self.imm(5,(0x42,0x50,0x60,0x70,0x80,0x90)[child]);self.imm(6,priority if priority is not None else max(1500,1499+child))
            self.imm(7,4096);self.imm(8,flags);self.imm(9,data+(0x40,0x88,0xc0,0xf0,0xf0,0xf0)[child]);self.call(0x100);self.cmp(3,0)
        def join(self,child,bad_output=False):
            off=(0,0x70,0xa0,0xf8,0x188,0x1b8)[child];result=(0,0x20,0x28,0x30,0x38,0x40)[child]
            self.ld(3,off)
            if bad_output:self.imm(4,0xd0122008)
            else:self.add(0x38810000|result)
            self.sc(44);self.cmp(3,0)
            if mode=="wide-value" and child==5:
                self.ld(8,result,1);self.ld(9,0x360);self.add(0x7d084a78);self.cmp(8,0)
            else:self.expect(result,(0,0x55,0x65,0x75,0x85,0x95)[child],1)
            self.ld(8,result,1);self.st(8,(0,0x78,0xd0,0x118,0x1a8,0x1c8)[child])
        def flag_create(self):
            self.imm(8,2 if mode in ("priority","priority-main") else 1);self.stw(8,0x140);self.imm(8,0x200);self.stw(8,0x144);self.imm(8,0x10000 if mode=="single" else 0x20000);self.stw(8,0x154)
            self.imm(3,data+0x160);self.imm(4,data+0x140);self.imm(5,4 if "cancel" in mode else 0);self.sc(82);self.cmp(3,0)
        def flag_wait(self):
            self.lwz(3,0x160);self.imm(4,1);self.imm(5,0x12);self.add(0x38c10038);self.imm(7,0);self.sc(85);self.cmp(3,0)
        def flag_destroy(self):
            self.lwz(3,0x160);self.sc(83);self.cmp(3,0)
        def mutex(self,op,arg=0):
            self.imm(3,data+0x140);self.imm(4,arg);self.call(0x2940+0x40*op);self.cmp(3,0)
        def owner(self,tid,waiters):
            self.lwz(8,0x140);self.cmp(8,tid);self.lwz(8,0x144);self.cmp(8,waiters)
        def finish(self):
            fail=len(self.w);self.add(0)
            for i in self.fail:self.w[i]=0x40820000|((fail-i)*4)
            assert len(self.w)*4<0x400,(mode,len(self.w))
            put(0x800+self.start,f'{len(self.w)}I',*self.w)
    def delay(c,n):
        c.imm(10,n);loop=len(c.w);c.add(0x394affff,0x2c0a0000);c.add(0x40820000|((loop-len(c.w))*4&65535))
    def until(c,off,value):
        loop=len(c.w);c.lwz(8,off);c.add(0x2c080000|value);c.add(0x40820000|((loop-len(c.w))*4&65535))
    def wait(c,off,clear=0,status=0):
        c.lwz(3,0x160);c.imm(4,1);c.imm(5,2|clear);c.imm(6,data+off);c.imm(7,100 if timed else 0);c.sc(85);c.add(mr(8,3))
        if status:
            c.imm(9,status);c.add(0x7c000000|8<<16|9<<11);c.fail.append(len(c.w));c.add(0)
        else:c.cmp(3,0)
    def setbit(c):
        c.lwz(3,0x160);c.imm(4,1);c.sc(87);c.cmp(3,0)
    def exit_call(c,wrapper):
        if wrapper:c.call(0x2900);c.add(0) # returning to guest after exit is failure
        else:c.sc(41)
    m=Code(0x500);m.imm(15,data);m.tls(0x1234,0);m.set_tls(0x1111,0x3333)
    if mode=='main-wrapper':m.imm(3,0x77);exit_call(m,True)
    elif mode=='registration-refused':m.imm(3,data+0x38);m.call(0x2940);m.add(0)
    else:
        m.spawn(0);m.ld(3,0x20);m.imm(4,data+0x28);m.sc(44);m.cmp(3,0);m.expect(0x28,0x47)
        for i,off in enumerate((0x78,0xd0,0x118,0x1a8,0x1c8)):
            if mode=='wide-value' and i==4:m.ld(8,off);m.ld(9,0x360);m.add(0x7d084a78);m.cmp(8,0)
            else:m.expect(off,0x55+i*16)
        m.tls(0x1111,0x3333);m.imm(3,0);m.sc(3)
    m.finish()
    w=Code(0x900);w.imm(15,data);w.cmp(3,0x42);w.cmp(2,0x2468);w.tls(0x1234,0);w.set_tls(0x2222,0x4444);w.add(0xf821ff81)
    w.imm(8,prog+0x2100);w.stw(8,0x180);w.imm(8,0x68ac);w.stw(8,0x184)
    w.imm(8,prog+0x2500);w.stw(8,0x1b0);w.imm(8,0x79bc);w.stw(8,0x1b4)
    if mode=='wide-value':
        w.imm(8,0x12345678);w.stw(8,0x360);w.imm(8,0x87654321);w.stw(8,0x364)
    if mode=='private-wait':w.flag_create()
    for i in range(1,6):w.spawn(i)
    if mode=='parent-early':w.imm(3,0x47);exit_call(w,True)
    elif mode=='tls-after-exit':
        delay(w,100);w.imm(8,0xd0114030);w.stw(8,0x364);w.lwz(12,0x364);w.ld(8,0,12);w.add(0)
    else:
        for i in ((1,2,3,4,5) if mode=='reverse-wrapper' else (5,4,3,2,1)):w.join(i)
        w.tls(0x2222,0x4444);w.add(0x38210080);w.imm(3,0x47);exit_call(w,mode in ('all-wrapper','reverse-wrapper','wide-value'))
    w.finish()
    for i,(start,toc) in enumerate(((0xd00,0x357c),(0x1100,0x4680),(0x1900,0x5790),(0x2100,0x68ac),(0x2500,0x79bc))):
        c=Code(start);c.imm(15,data);c.cmp(3,0x50+i*16);c.cmp(2,toc);c.tls(0x1234,0);c.set_tls(0x5555+i,0x6666+i)
        c.imm(3,data+0x300+8*i);c.call(0x340);c.cmp(3,0);c.expect(0x300+8*i,0x1000003+i)
        c.ld(3,0x300+8*i);c.imm(4,data+0x340+4*i);c.sc(48);c.cmp(3,0);c.lwz(8,0x340+4*i);c.cmp(8,1500+i)
        if mode=='private-wait' and i==0:
            until(c,0x260,1);c.lwz(3,0x160);c.imm(4,1);c.imm(5,2);c.lwz(6,0x264);c.imm(7,0);c.sc(85);c.add(0)
        if mode=='private-wait' and i==4:
            c.imm(8,0xd0154030);c.stw(8,0x264);c.imm(8,1);c.stw(8,0x260);delay(c,80)
        if mode=='mutex-owner' and i==4:
            c.imm(8,2);c.stw(8,0x158);c.imm(8,0x20);c.stw(8,0x15c);c.mutex(0,data+0x158);c.mutex(1)
        c.tls(0x5555+i,0x6666+i)
        if mode=='bad-tp' and i==4:c.add(0x3dadffff)
        if mode=='wide-value' and i==4:c.ld(3,0x360)
        else:c.imm(3,0x55+i*16)
        exit_call(c,mode in ('all-wrapper','reverse-wrapper','wide-value') or i==4 or (mode=='tls-after-exit' and i==0))
        c.finish()
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='all-wrapper')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
