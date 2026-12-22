#!/usr/bin/env python3
"""Owned actual four-way detached guest flags/mutexes and cleanup."""
import argparse,struct
from pathlib import Path
from make_lv2_zombie_master_fixture import image as zombie_image
MODES=('quartet-exit','quartet-capacity','joinable-capacity','stale-master','detached-join-fourth','fourth-foreign-join','fourth-invalid-tp','fourth-raw','main-exit-live','pair-flag','pair-cancel','pair-timeout','mutex-transfer','mutex-owner-exit')
def image(mode='quartet-exit'):
    assert mode in MODES
    b=bytearray(zombie_image('orphan-preserve'));prog=0x18000;data=0x23000;old_ph=0x3500;ph=0x4100
    headers=bytes(b[old_ph:old_ph+5*56]);b.extend(bytes(ph+len(headers)-len(b)));b[old_ph:ph]=bytes(ph-old_ph);b[ph:ph+len(headers)]=headers
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(32,'Q',ph);put(ph+3*56+32,'QQ',0x3900,0x3900);put(0x500+64+16,'QQQ',prog,0x800,0x3900)
    timed=mode=='pair-timeout'
    if mode.startswith('mutex-'):
        put(0x16c+6,'H',5);put(0x1e0,'III',0x2f85c0ef,0x1573dc3f,0x1bc200f4)
        put(0x500+5*64+32,'Q',28);put(0x500+4*64+32,'Q',28)
        for i,slot in enumerate((0x3010,0x3014,0x3018)):
            addr=0x2940+0x40*i;put(0x310+4*i,'I',prog+addr)
            words=[0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,0x3d600002,0x816b0000|slot,0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020]
            put(0x800+addr,'I'*len(words),*words)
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
    def main_join(c,i,out=None):
        c.imm(3,0x1000003+i)
        if out=='zombie-stack':c.lwz(4,0x364)
        else:c.imm(4,data+0x3a0+8*i)
        c.sc(44);c.cmp(3,0);c.expect(0x3a0+8*i,0x55+i*16)
    def create_detached(c,i,flags=0):
        c.imm(3,data+0x440+8*i);c.imm(4,data+0x400+8*i);c.imm(5,0x80+i);c.imm(6,1500);c.imm(7,4096);c.imm(8,flags);c.imm(9,data+0xf0);c.call(0x100);c.cmp(3,0)
    def attempt_join(c,tid):
        c.imm(3,tid);c.imm(4,data+0x530);c.sc(44);c.add(0)
    m=Code(0x500);m.imm(15,data);m.tls(0x1234,0);m.set_tls(0x1111,0x3333);m.spawn(0)
    m.ld(3,0x20);m.imm(4,data+0x28);m.sc(44);m.cmp(3,0);m.expect(0x28,0x47);m.tls(0x1111,0x3333)
    for i,entry in enumerate((0x2a00,0x2d00,0x3100,0x3500,0x2a00)):
        m.imm(8,prog+entry);m.stw(8,0x400+8*i);m.imm(8,0x8640+i*4);m.stw(8,0x404+8*i)
    if mode.startswith('pair-'):
        m.imm(8,0x1234);m.st(8,0x588);m.st(8,0x590);m.st(8,0x580);m.flag_create()
    if mode.startswith('mutex-'):
        m.imm(8,2);m.stw(8,0x158);m.imm(8,0x20);m.stw(8,0x15c);m.mutex(0,data+0x158)
    for i in range(4):create_detached(m,i)
    if mode in ('quartet-capacity','joinable-capacity'):create_detached(m,4,1 if mode=='joinable-capacity' else 0)
    elif mode=='stale-master':attempt_join(m,0x1000002)
    elif mode=='detached-join-fourth':attempt_join(m,0x100000b)
    elif mode=='main-exit-live':pass
    else:
        if mode in ('pair-flag','pair-cancel'):
            until(m,0x4d0,1);until(m,0x4d4,1);delay(m,40)
            if mode=='pair-flag':setbit(m)
            else:m.lwz(3,0x160);m.imm(4,data+0x580);m.sc(132);m.cmp(3,0);m.lwz(8,0x580);m.cmp(8,2)
        m.imm(3,1);m.sc(142);m.cmp(3,0);delay(m,100)
        if mode.startswith('pair-'):m.flag_destroy()
        for i in range(4):
            m.expect(0x440+8*i,0x1000008+i);m.expect(0x480+8*i,0x1000008+i)
    m.imm(3,0);m.sc(3);m.finish()
    for i,entry in enumerate((0x2a00,0x2d00,0x3100,0x3500)):
        c=Code(entry);c.imm(15,data);c.cmp(2,0x8640+i*4);c.cmp(3,0x80+i);c.tls(0x1234,0);c.set_tls(0x7777+i,0x8888+i)
        c.imm(3,data+0x480+8*i);c.call(0x340);c.cmp(3,0);c.expect(0x480+8*i,0x1000008+i)
        c.ld(3,0x480+8*i);c.imm(4,data+0x500+4*i);c.sc(48);c.cmp(3,0);c.lwz(8,0x500+4*i);c.cmp(8,1500)
        if i==3 and mode=='fourth-foreign-join':attempt_join(c,0x1000003)
        if i>=2 and mode.startswith('pair-'):
            c.imm(8,1);c.stw(8,0x4d0+4*(i-2))
            status=0x80010013 if mode=='pair-cancel' else 0x8001000b if mode=='pair-timeout' else 0
            wait(c,0x588+8*(i-2),status=status);c.expect(0x588+8*(i-2),4 if mode=='pair-cancel' else 0 if mode=='pair-timeout' else 1)
        if mode=='mutex-transfer' and i==0:
            c.mutex(1);c.owner(0x1000008,0);c.imm(8,1);c.stw(8,0x4d0);until(c,0x4d4,1);delay(c,40);c.owner(0x1000008,1);c.mutex(2)
        if mode=='mutex-transfer' and i==3:
            until(c,0x4d0,1);c.imm(8,1);c.stw(8,0x4d4);c.mutex(1);c.owner(0x100000b,0);c.mutex(2)
        if mode=='mutex-owner-exit' and i==3:c.mutex(1);c.owner(0x100000b,0)
        delay(c,50)
        c.tls(0x7777+i,0x8888+i);c.imm(8,1);c.stw(8,0x4c0+4*i);c.imm(3,0x9a+i)
        if i==3 and mode=='fourth-invalid-tp':c.add(0x3dadffff)
        exit_call(c,not (i==3 and mode=='fourth-raw'));c.finish()
    return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=MODES,default='quartet-exit')
    a=p.parse_args();a.output.write_bytes(image(a.mode))
