#!/usr/bin/env python3
"""Owned third poster following fourth actual detached waiter."""
import argparse,struct
from pathlib import Path
from make_lv2_detached_quartet_fixture import image as base
MODES=('normal','wrong-argument','wrong-descriptor','bad-output','stale-join','duplicate-poster','no-waiter','raw-exit','invalid-tp')
def image(mode='normal'):
    assert mode in MODES
    b=bytearray(base('mutex-transfer'));prog=0x18000;data=0x23000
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
        def spawn(self,child,out=None,desc=None,priority=None,flags=1,name=None,argument=None):
            # child 0: master; 1..5: actual siblings
            d=(0x38,0x80,0xb8,0xe8,0x180,0x1b0)[child];o=(0x20,0x70,0xa0,0xf8,0x188,0x1b8)[child]
            self.imm(3,data+(out if out is not None else o));self.imm(4,data+(desc if desc is not None else d))
            if out is not None and data+out>=0x80000000:self.add(0x78630020)
            if desc is not None and data+desc>=0x80000000:self.add(0x78840020)
            self.imm(5,(0x42,0x50,0x60,0x70,0x80,0x90)[child] if argument is None else argument);self.imm(6,priority if priority is not None else max(1500,1499+child))
            self.imm(7,4096);self.imm(8,flags);self.imm(9,data+((0x40,0x88,0xc0,0xf0,0xf0,0xf0)[child] if name is None else name))
            if name is not None and data+name>=0x80000000:self.add(0x79290020)
            self.call(0x100);self.cmp(3,0)
        def finish(self):
            fail=len(self.w);self.add(0)
            for i in self.fail:self.w[i]=0x40820000|((fail-i)*4)
            assert len(self.w)*4<0x400,(mode,len(self.w))
            put(0x800+self.start,f'{len(self.w)}I',*self.w)
    def delay(c,n):
        c.imm(10,n);loop=len(c.w);c.add(0x394affff,0x2c0a0000);c.add(0x40820000|((loop-len(c.w))*4&65535))
    def until(c,off,value):
        loop=len(c.w);c.lwz(8,off);c.add(0x2c080000|value);c.add(0x40820000|((loop-len(c.w))*4&65535))
    def exit_call(c,wrapper):
        if wrapper:c.call(0x2900);c.add(0) # returning to guest after exit is failure
        else:c.sc(41)


    def identity(c,out,tid):
        c.imm(3,data+out);c.call(0x340);c.cmp(3,0);c.expect(out,tid)
    def mainjoin(c,off,out,value):
        c.ld(3,off);c.imm(4,data+out);c.sc(44);c.cmp(3,0);c.expect(out,value)

    def status(c,code):
        if code:
            c.add(mr(8,3));c.imm(9,code);c.add(0x7c000000|8<<16|9<<11);c.fail.append(len(c.w));c.add(0)
        else:c.cmp(3,0)
    def sem(c,n,arg=0,result=0):
        c.lwz(3,0x330);c.imm(4,arg);c.sc(n);status(c,result)
    def sleep(c,seconds=1):
        c.imm(3,seconds);c.sc(142);c.cmp(3,0)
    def expect32(c,off,value):
        c.lwz(8,off);c.cmp(8,value)
    def create_sem(c,out):
        c.imm(3,data+out);c.imm(4,data+0x300);c.imm(5,0);c.imm(6,1);c.sc(90);c.cmp(3,0)
    m=Code(0x500);m.imm(15,data);m.tls(0x1234,0);m.set_tls(0x1111,0x2222);m.spawn(0)
    mainjoin(m,0x20,0x28,0x47);m.tls(0x1111,0x2222);m.spawn(1)
    mainjoin(m,0x70,0x78,0x55);m.expect(0x70,0x100000d)
    m.imm(8,1);m.stw(8,0x300);m.imm(8,0x200);m.stw(8,0x304)
    create_sem(m,0x330)
    for off,entry in ((0x400,0x2a00),(0x408,0x2d00),(0x410,0x3500),(0x418,0x3500)):
        m.imm(8,prog+entry);m.stw(8,off);m.imm(8,0x8640);m.stw(8,off+4)
    m.spawn(2,priority=1500,flags=0);m.expect(0xa0,0x100000e);until(m,0x350,1);delay(m,40)
    sem(m,114,data+0x354);expect32(m,0x354,0)
    m.spawn(3,desc=0x400,priority=1500,flags=0)
    m.expect(0xf8,0x100000f);until(m,0x374,1);delay(m,40)
    sem(m,114,data+0x354);expect32(m,0x354,0)
    # Separate actual guest code block keeps bounded fixed worker entries intact.
    m.add(branch(m.start+len(m.w)*4,0x3100));m.finish()
    m=Code(0x3100)
    m.spawn(4,out=0x440,desc=0x408,priority=1500,flags=0,argument=900000000)
    m.expect(0x440,0x1000010);until(m,0x388,1);delay(m,40);sem(m,114,data+0x354);expect32(m,0x354,0)
    m.spawn(5,out=0x448,desc=0x410,priority=1500,flags=1,argument=1);m.expect(0x448,0x1000011)
    mainjoin(m,0x448,0x450,0x95)
    m.add(branch(m.start+len(m.w)*4,0x1900));m.finish()
    m=Code(0x1900)
    sleep(m,2);expect32(m,0x360,1);expect32(m,0x378,0);expect32(m,0x38c,0)
    sem(m,114,data+0x354);expect32(m,0x354,0)
    m.spawn(5,out=0x460,desc=0x410,priority=1500,flags=1,argument=2);m.expect(0x460,0x1000012)
    if mode=='before-second-join':m.spawn(2,out=0x480,desc=0xb8,priority=1500,flags=0,argument=0)
    mainjoin(m,0x460,0x468,0x96)
    sleep(m,1 if mode=='wrong-time' else 2)
    expect32(m,0x360,1);expect32(m,0x378,1);expect32(m,0x38c,1)
    sem(m,114,data+0x354);expect32(m,0x354,0)
    if mode=='extra-sleep':sleep(m)
    m.add(branch(m.start+len(m.w)*4,0x2100));m.finish()
    m=Code(0x2100)
    opts={'out':0x480,'desc':0xb8,'priority':1500,'flags':0,'argument':0}
    if mode=='wrong-arg':opts['argument']=1
    if mode=='wrong-flags':opts['flags']=1
    if mode=='bad-output':opts['out']=0xd0104030-data
    m.spawn(2,**opts);m.expect(0x480,0x1000013)
    until(m,0x490,1);delay(m,40);sem(m,114,data+0x354);expect32(m,0x354,0)
    if mode=='no-waiter':sem(m,94,1);sleep(m)
    poster={'out':0x4a0,'desc':0x410,'priority':1500,'flags':1,'argument':30}
    if mode=='wrong-argument':poster['argument']=29
    if mode=='wrong-descriptor':poster['desc']=0x418
    if mode=='bad-output':poster['out']=0xd0104030-data
    m.spawn(5,**poster);m.expect(0x4a0,0x1000014)
    if mode=='stale-join':mainjoin(m,0x460,0x498,0x96)
    mainjoin(m,0x4a0,0x4a8,0x98)
    sleep(m,2);expect32(m,0x494,0)
    sem(m,114,data+0x354);expect32(m,0x354,0)
    if mode=='duplicate-poster':m.spawn(5,**poster)
    sem(m,94,1);sleep(m);expect32(m,0x494,1)
    sem(m,91)
    m.imm(3,0);m.sc(3);m.finish()
    for i,entry in enumerate((0x900,0xd00)):
        w=Code(entry);w.imm(15,data);w.cmp(3,0x42 if i==0 else 0x50);w.tls(0x1234,0);w.set_tls(0x3333+i,0x4444+i)
        identity(w,0x340+8*i,0x1000002 if i==0 else 0x100000d);delay(w,40);w.tls(0x3333+i,0x4444+i);w.imm(3,0x47 if i==0 else 0x55);exit_call(w,True);w.finish()
    for i,entry in enumerate((0x1100,0x2a00,0x2d00)):
        c=Code(entry);c.imm(15,data)
        if i==0:
            c.add(0x2c030000);c.add(0x41820000|((0x2500-(c.start+len(c.w)*4))&0xfffc))
        if i==2:c.add(mr(16,3))
        c.cmp(3,900000000 if i==2 else 0x60+0x10*i)
        c.tls(0x1234,0);c.set_tls(0x7777+i,0x8888+i)
        identity(c,(0x368,0x380,0x390)[i],0x100000e+i)
        c.imm(8,1);c.stw(8,(0x350,0x374,0x388)[i])
        if i==2:
            # No injected time: use actual 64-bit guest thread argument as wait timeout.
            c.lwz(3,0x330);c.add(mr(4,16));c.sc(92);status(c,0)
        else:sem(c,92)
        c.tls(0x7777+i,0x8888+i);c.imm(8,1);c.stw(8,(0x360,0x378,0x38c)[i])
        if i==2 and mode=="before-second-reap":sem(c,92)
        c.imm(3,0x65+0x10*i)
        exit_call(c,True);c.finish()
    # Same actual descriptor; argument selects the continuation in one guest routine.
    w=Code(0x3500);w.imm(15,data);w.add(0x2c030002)
    w.add(0x41820000|((0x3700-(w.start+len(w.w)*4))&0xfffc))
    w.add(0x2c03001e)
    w.add(0x41820000|((0x3300-(w.start+len(w.w)*4))&0xfffc))
    w.cmp(3,1);w.add(mr(16,3));w.tls(0x1234,0);w.set_tls(0x777a,0x888b);identity(w,0x458,0x1000011)
    sleep(w);w.lwz(3,0x330);w.add(mr(4,16));w.sc(94);status(w,0)
    w.tls(0x777a,0x888b);w.imm(3,0x95);exit_call(w,True);w.finish()
    w=Code(0x3700);w.cmp(3,2);w.add(mr(16,3));w.tls(0x1234,0);w.set_tls(0x777b,0x888c);identity(w,0x470,0x1000012)
    sleep(w);w.lwz(3,0x330);w.add(mr(4,16));w.sc(94);status(w,0)
    w.tls(0x777b,0x888c);w.imm(3,0x96)
    exit_call(w,True);w.finish()
    w=Code(0x3300);w.cmp(3,30);w.add(mr(16,3));w.tls(0x1234,0);w.set_tls(0x777e,0x888f)
    identity(w,0x4b0,0x1000014);sleep(w)
    w.lwz(3,0x330);w.add(mr(4,16));w.sc(94);status(w,0x8001000a)
    w.tls(0x777e,0x888f);w.imm(3,0x98)
    if mode=='invalid-tp':w.add(0x3dadffff)
    exit_call(w,mode!='raw-exit');w.finish()
    # Actual new detached generation reaches the same descriptor with argument zero.
    c=Code(0x2500);c.cmp(3,0);c.tls(0x1234,0);c.set_tls(0x777d,0x888e);identity(c,0x488,0x1000013)
    c.imm(8,1);c.stw(8,0x490);sem(c,92)
    c.tls(0x777d,0x888e);c.imm(8,1);c.stw(8,0x494);c.imm(3,0x97)
    exit_call(c,True);c.finish()
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='normal')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
