#!/usr/bin/env python3
"""Owned three detached semaphore waiters and actual first joinable poster."""
import argparse,struct
from pathlib import Path
from make_lv2_detached_quartet_fixture import image as base
MODES=('normal','overflow-poster','poster-capacity','poster-live-capacity','bad-arg','wrong-flags','before-third-wait','before-third-create','peer-wake','short-third','elapsed-deadline','aliased-output','aliased-descriptor','aliased-name','main-exit-live','poster-raw','poster-bad-tp','poster-bad-join-output','poster-wrong-join','poster-deadlock')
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
    if mode=='different-semaphore':create_sem(m,0x334)
    for off,entry in ((0x400,0x2a00),(0x408,0x2d00),(0x410,0x3500)):
        m.imm(8,prog+entry);m.stw(8,off);m.imm(8,0x8640);m.stw(8,off+4)
    m.spawn(2,priority=1500,flags=0);m.expect(0xa0,0x100000e);until(m,0x350,1);delay(m,40)
    sem(m,114,data+0x354);expect32(m,0x354,0)
    m.spawn(3,desc=0x400,priority=1500,flags=0)
    if mode!='second-not-waiting':
        m.expect(0xf8,0x100000f);until(m,0x374,1);delay(m,40)
        sem(m,114,data+0x354);expect32(m,0x354,0)
    # Separate actual guest code block keeps bounded fixed worker entries intact.
    m.add(branch(m.start+len(m.w)*4,0x3100));m.finish()
    m=Code(0x3100)
    if mode!='before-third-create':
        m.spawn(4,out=0x440,desc=0x408,priority=1500,flags=0,argument=100 if mode=='short-third' else 900000000)
        m.expect(0x440,0x1000010)
        if mode!='before-third-wait':
            until(m,0x388,1);delay(m,40);sem(m,114,data+0x354);expect32(m,0x354,0)
    if mode=='peer-wake':
        sem(m,94,1);sleep(m);expect32(m,0x360,1)
    if mode=='elapsed-deadline':sleep(m)
    opts={'out':0x448,'desc':0x410,'priority':1500,'flags':1,'argument':1}
    if mode=='bad-arg':opts['argument']=2
    if mode=='wrong-flags':opts['flags']=0
    if mode=='aliased-output':opts['out']=0xd0174030-data
    if mode=='aliased-descriptor':opts['desc']=0xd0172000-data
    if mode=='aliased-name':opts['name']=0xd0172008-data
    m.spawn(5,**opts);m.expect(0x448,0x1000011)
    if mode=='poster-live-capacity':m.spawn(5,**opts)
    elif mode=='main-exit-live':pass
    elif mode=='poster-bad-join-output':
        m.ld(3,0x448);m.imm(4,0xd0192000);m.add(0x78840020);m.sc(44);m.add(0)
    elif mode=='poster-wrong-join':mainjoin(m,0x440,0x358,0x85)
    else:
        mainjoin(m,0x448,0x450,0x95)
        # Actual poster join returned after one post; first waiter reaps on its own.
        until(m,0x360,1);delay(m,40);expect32(m,0x378,0);expect32(m,0x38c,0)
        if mode=='poster-capacity':m.spawn(5,**opts)
        sem(m,94,2);sleep(m);expect32(m,0x378,1);expect32(m,0x38c,1);sem(m,91)
    m.imm(3,0);m.sc(3);m.finish()
    for i,entry in enumerate((0x900,0xd00)):
        w=Code(entry);w.imm(15,data);w.cmp(3,0x42 if i==0 else 0x50);w.tls(0x1234,0);w.set_tls(0x3333+i,0x4444+i)
        identity(w,0x340+8*i,0x1000002 if i==0 else 0x100000d);delay(w,40);w.tls(0x3333+i,0x4444+i);w.imm(3,0x47 if i==0 else 0x55);exit_call(w,True);w.finish()
    for i,entry in enumerate((0x1100,0x2a00,0x2d00)):
        c=Code(entry);c.imm(15,data)
        if i==2:c.add(mr(16,3))
        c.cmp(3,(100 if mode=="short-third" else 900000000) if i==2 else 0x60+0x10*i)
        c.tls(0x1234,0);c.set_tls(0x7777+i,0x8888+i)
        identity(c,(0x368,0x380,0x390)[i],0x100000e+i)
        if i==2 and mode in ('aliased-descriptor','aliased-name'):
            c.imm(14,0xd0172000);c.add(0x79ce0020)
            for off,value in ((0,prog+0x3500),(4,0x8640),(8,0x706f7374),(12,0)):
                c.imm(8,value);c.add(0x90000000|8<<21|14<<16|off)
        c.imm(8,1);c.stw(8,(0x350,0x374,0x388)[i])
        if i==2:
            # No injected time: use actual 64-bit guest thread argument as wait timeout.
            c.lwz(3,0x330);c.add(mr(4,16));c.sc(92);status(c,0x8001000b if mode=='poster-deadlock' else 0)
        elif i==1 and mode=='different-semaphore':
            c.lwz(3,0x334);c.imm(4,0);c.sc(92);status(c,0)
        else:
            timed=(mode=='first-timed' and i==0) or (mode=='second-timed' and i==1)
            sem(c,92,100 if timed else 0,0x8001000b if timed else 0)
        c.tls(0x7777+i,0x8888+i);c.imm(8,1);c.stw(8,(0x360,0x378,0x38c)[i]);c.imm(3,0x65+0x10*i)
        if i==2 and mode=='third-invalid-tp':c.add(0x3dadffff)
        exit_call(c,not(i==2 and mode=='third-raw-exit'));c.finish()
    w=Code(0x3500);w.imm(15,data);w.cmp(3,1);w.add(mr(16,3));w.tls(0x1234,0);w.set_tls(0x777a,0x888b);identity(w,0x458,0x1000011)
    if mode=='poster-deadlock':sem(w,92)
    else:
        sleep(w)
        if mode=='overflow-poster':sem(w,94,5,0x8001000a)
        w.lwz(3,0x330);w.add(mr(4,16));w.sc(94);status(w,0)
    w.tls(0x777a,0x888b);w.imm(3,0x95)
    if mode=='poster-bad-tp':w.add(0x3dadffff)
    exit_call(w,mode!='poster-raw');w.finish()
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='normal')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
