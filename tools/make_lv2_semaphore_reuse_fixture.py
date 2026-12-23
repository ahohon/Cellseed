#!/usr/bin/env python3
"""Owned actual second sequential joinable, fresh ID and mapping reuse."""
import argparse,struct
from pathlib import Path
from make_lv2_detached_quartet_fixture import image as base
MODES=('normal','after-exit','stale-join','second-raw','first-raw','third-capacity','before-join','nested-before','second-invalid-tp','detached-refusal','foreign-join')
def image(mode='normal'):
    assert mode in MODES
    b=bytearray(base('mutex-transfer'));prog=0x18000;data=0x23000;timed=False
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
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


    def identity(c,out,tid):
        c.imm(3,data+out);c.call(0x340);c.cmp(3,0);c.expect(out,tid)
    def mainjoin(c,off,out,value):
        c.ld(3,off);c.imm(4,data+out);c.sc(44);c.cmp(3,0);c.expect(out,value)
    m=Code(0x500);m.imm(15,data);m.tls(0x1234,0);m.set_tls(0x1111,0x2222);m.spawn(0)
    if mode=='before-join':m.spawn(1)
    mainjoin(m,0x20,0x28,0x47);m.tls(0x1111,0x2222)
    if mode=='detached-refusal':m.spawn(1,flags=0)
    else:m.spawn(1)
    m.expect(0x70,0x100000d)
    if mode=='stale-join':mainjoin(m,0x20,0x320,0x47)
    if mode=='after-exit':delay(m,300)
    mainjoin(m,0x70,0x78,0x55)
    if mode=='third-capacity':m.spawn(1)
    m.tls(0x1111,0x2222);m.imm(3,0);m.sc(3);m.finish()
    w=Code(0x900);w.imm(15,data);w.cmp(3,0x42);w.tls(0x1234,0);w.set_tls(0x3333,0x4444);identity(w,0x340,0x1000002)
    if mode=='nested-before':w.spawn(1);w.join(1)
    delay(w,50)
    w.tls(0x3333,0x4444);w.imm(3,0x47);exit_call(w,mode!='first-raw');w.finish()
    c=Code(0xd00);c.imm(15,data);c.cmp(3,0x50);c.tls(0x1234,0);c.set_tls(0x5555,0x6666);identity(c,0x348,0x1000003 if mode=='nested-before' else 0x100000d)
    if mode=='foreign-join':mainjoin(c,0x20,0x320,0x47)
    delay(c,50);c.tls(0x5555,0x6666);c.imm(3,0x55)
    if mode=='second-invalid-tp':c.add(0x3dadffff)
    exit_call(c,mode!='second-raw');c.finish()
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='normal')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
