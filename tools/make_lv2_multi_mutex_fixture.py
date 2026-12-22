#!/usr/bin/env python3
"""Owned actual multiwait lwmutex ordering and timeout fixture."""
import argparse,struct
from pathlib import Path
from make_lv2_detached_quartet_fixture import image as base
MODES=('fifo','priority','recursive','timeout-all','timeout-one','atomic-unlock','atomic-timeout','priority-main','alias-deadline')
def image(mode='fifo'):
    assert mode in MODES
    b=bytearray(base('mutex-transfer'));prog=0x18000;data=0x23000;timed=mode in ('timeout-all','atomic-timeout','alias-deadline')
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

    def lock(c,timeout=0,status=0):
        c.imm(3,data+0x140);c.imm(4,timeout);c.call(0x2980)
        if status:
            c.add(mr(8,3));c.imm(9,status);c.add(0x7c000000|8<<16|9<<11);c.fail.append(len(c.w));c.add(0)
        else:c.cmp(3,0)
    alias=mode=='alias-deadline'
    mainwait=mode.startswith('atomic-') or mode=='priority-main' or alias
    m=Code(0x500);m.imm(15,data);m.spawn(0)
    if mainwait:
        until(m,0x250,1);m.imm(8,1);m.stw(8,0x254)
        if alias:
            m.lwz(3,0x330);m.imm(4,1);m.imm(5,2);m.imm(6,data+0x140);m.imm(7,100);m.sc(85);m.add(0)
        else:lock(m,100 if timed else 0,0x8001000b if timed else 0)
        if not timed:m.owner(1,0);m.mutex(2)
    m.ld(3,0x20);m.imm(4,data+0x28);m.sc(44);m.cmp(3,0);m.expect(0x28,0x47);m.imm(3,0);m.sc(3);m.finish()
    w=Code(0x900);w.imm(15,data)
    w.imm(8,2 if mode in ('priority','priority-main') else 1);w.stw(8,0x158);w.imm(8,0x10 if mode=='recursive' else 0x20);w.stw(8,0x15c);w.mutex(0,data+0x158);lock(w)
    if alias:
        w.imm(8,1);w.stw(8,0x300);w.imm(8,0x200);w.stw(8,0x304);w.imm(8,0x20000);w.stw(8,0x314);w.imm(3,data+0x330);w.imm(4,data+0x300);w.imm(5,0);w.sc(82);w.cmp(3,0)
    if mode=='recursive':lock(w)
    for i in range(1,4):w.spawn(i)
    for i in range(3):until(w,0x240+4*i,1)
    delay(w,40);w.owner(0x1000002,3)
    if mainwait:
        w.imm(8,1);w.stw(8,0x250);until(w,0x254,1);delay(w,40);w.owner(0x1000002,3 if alias else 4)
    if mode=='recursive':w.mutex(2);w.owner(0x1000002,3)
    if timed or mode=='timeout-one':
        w.imm(3,1);w.sc(142);w.cmp(3,0);w.owner(0x1000002,0 if timed else 2)
    w.mutex(2)
    for i in range(1,4):w.join(i)
    w.imm(3,0x47);exit_call(w,True);w.finish()
    order=(0,1,2) if mode=='priority' else (1,2,0)
    if mode=='timeout-one':order=(2,0)
    for i,entry in enumerate((0xd00,0x1100,0x1900)):
        c=Code(entry);c.imm(15,data)
        if i!=1:delay(c,(160,0,20)[i])
        c.imm(8,1);c.stw(8,0x240+4*i)
        timeout=timed or (mode=='timeout-one' and i==1)
        lock(c,100 if timeout else 0,0x8001000b if timeout else 0)
        if not timeout:
            rank=order.index(i);c.owner(0x1000003+i,len(order)-1-rank+int(mainwait));c.lwz(8,0x270);c.cmp(8,rank)
            c.imm(8,rank+1);c.stw(8,0x270);c.mutex(2)
        c.imm(3,0x55+16*i);exit_call(c,True);c.finish()
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='fifo')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
