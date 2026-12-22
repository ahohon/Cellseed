#!/usr/bin/env python3
"""Owned actual two-PPU ELF: lwmutex owner/queue/transfer/timeout/lifecycle."""
import struct
from make_lv2_thread_pair_fixture import image as thread_image
MODES=('handoff','recursive','nonrecursive','timeout','deadlock','reverse','worker-held-exit','main-held-exit','reap','forged','mixed','mixed-equal','priority','priority-bad')
def image(mode='handoff'):
    assert mode in MODES
    b=bytearray(thread_image());old_ph=0xd00;new_ph=0x1900;prog=0x18000;data=0x23000
    headers=bytes(b[old_ph:old_ph+5*56]);b.extend(bytes(new_ph+len(headers)-len(b)));b[old_ph:new_ph]=bytes(new_ph-old_ph);b[new_ph:new_ph+len(headers)]=headers
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(32,'Q',new_ph);put(new_ph+3*56+32,'QQ',0x1100,0x1100)
    put(0x500+64+16,'QQQ',prog,0x800,0x1100)
    put(new_ph+56+32,'Q',0xe0)
    # Extend the second real sysPrxForUser module record with 4 additional
    # actual imports, nonoverlapping NID table and slots.
    put(0x16c+6,'H',5)
    put(0x1dc,'IIII',0x2f85c0ef,0x1573dc3f,0x1bc200f4,0xc3476d0c)
    put(0x30c,'IIII',prog+0xd00,prog+0xd40,prog+0xd80,prog+0xdc0)
    put(0x500+5*64+32,'Q',28);put(0x500+4*64+32,'Q',28)
    # Dirty initial control blocks, attributes and distinct untouched pads.
    put(0x370,'IIIIII',0xaabbccdd,0x12345678,0xdeadbeef,0xbadf00d,0x11221122,0xcafef00d)
    put(0x388,'IIQ',2,0x10 if mode=='recursive' else 0x20,0x4d55544558303031)
    put(0x398,'IIIIII',0x99887766,0x87654321,0xaaaaaaaa,0xbbbbbbbb,0x33443344,0xdeadbeef)
    put(0x3b0,'IIQ',2,0x20,0x4d55544558303032)
    if mode.startswith('mixed'):
        put(0x398,'IIQIIQ',2,0x200,0,0,0x20000,0x4d49584544464c47)
        put(0x3b8,'II',0xdeadbeef,0)
    put(0x3c0,'IIQQQ',0,0,0x1122334455667788,0x8877665544332211,0xabcdef0123456789)
    def branch(origin,target,link=False):return 0x48000000|((target-origin)&0x03fffffc)|int(link)
    for start,old,new in ((0x380,0,0x500),(0x400,0x180,0x900)):
        matches=[i for i in range(start,start+0x80,4) if struct.unpack_from('>I',b,0x800+i)[0]==branch(i,old)]
        assert len(matches)==1
        put(0x800+matches[0],'I',branch(matches[0],new))
    def wrap(off,slot):
        words=[0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,0x3d600002,0x816b0000|slot,
            0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020]
        put(off,f'{len(words)}I',*words)
    for i,slot in enumerate((0x300c,0x3010,0x3014,0x3018)):wrap(0x1500+0x40*i,slot)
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
        def ld(self,r,off):self.add(0xe8000000|r<<21|15<<16|off)
        def lwz(self,r,off):self.add(0x80000000|r<<21|15<<16|off)
        def st(self,r,off):self.add(0xf8000000|r<<21|15<<16|off)
        def stw(self,r,off):self.add(0x90000000|r<<21|15<<16|off)
        def call(self,target):self.add(branch(self.start+len(self.w)*4,target,True))
        def sc(self,n):self.imm(11,n);self.add(0x44000002)
        def op(self,n,obj=0x70,arg=0,rc=0):
            self.imm(3,data+obj);self.imm(4,arg);self.call(0xd00+0x40*n);self.cmp(3,rc)
        def mutex_create(self,obj=0x70,attr=0x88):
            self.op(0,obj,data+attr);self.owner(obj,0xffffffff,0)
        def lock(self,obj=0x70,timeout=0,rc=0):self.op(1,obj,timeout,rc)
        def unlock(self,obj=0x70,rc=0):self.op(2,obj,0,rc)
        def destroy(self,obj=0x70,rc=0):self.op(3,obj,0,rc)
        def expect_word(self,off,value):self.lwz(8,off);self.cmp(8,value)
        def expect_dword(self,off,value):self.ld(8,off);self.cmp(8,value)
        def owner(self,obj,owner,waiters):
            # lwz is unsigned: compare a high sentinel via separate high
            # half and low half, avoiding sign-extended immediate comparison.
            self.lwz(8,obj)
            if owner>=0x80000000:
                # rldicl/rldic unsupported? compare high sentinel with
                # zero-extended mask loaded from a second dirty guest word.
                # cmpw (32-bit) checks exactly the architectural owner field.
                self.imm(9,owner);self.add(0x7c084800);self.fail.append(len(self.w));self.add(0)
            else:self.cmp(8,owner)
            self.expect_word(obj+4,waiters)
        def mark(self,off):self.imm(8,1);self.stw(8,off)
        def wait_mark(self,off,delay=0):
            loop=len(self.w);self.lwz(8,off);self.add(0x2c280001);self.add(0x40820000|((loop-len(self.w))*4&65535));self.add(*([0x60000000]*delay))
        def spawn(self):
            self.imm(3,data+0x20);self.imm(4,data+0x38);self.imm(5,0x42);self.imm(6,1500);self.imm(7,4096);self.imm(8,1);self.imm(9,data+0x40);self.call(0x100);self.cmp(3,0)
        def join(self):
            self.ld(3,0x20);self.imm(4,data+0x28);self.sc(44);self.cmp(3,0);self.expect_dword(0x28,0x47)
        def finish(self):
            fail=len(self.w);self.add(0)
            for i in self.fail:self.w[i]=0x40820000|((fail-i)*4)
            assert len(self.w)*4<0x400,(mode,len(self.w))
            put(0x800+self.start,f'{len(self.w)}I',*self.w)
    m=Code(0x500);m.imm(15,data)
    m.mutex_create()
    if mode=='forged':
        m.imm(8,0x12345678);m.stw(8,0x80);m.lock();m.finish()
    else:
        if mode!='reverse':
            m.lock();m.owner(0x70,1,0)
        if mode=='recursive':m.lock();m.expect_word(0x7c,1)
        if mode=='nonrecursive':m.lock(rc=0x80010008);m.owner(0x70,1,0)
        if mode.startswith('mixed'):
            m.imm(3,data+0xb8);m.imm(4,data+0x98);m.imm(5,0);m.sc(82);m.cmp(3,0)
        m.spawn()
        if mode=='main-held-exit':
            m.join()
        elif mode=='reverse':
            m.wait_mark(0xc0);m.mark(0xc4);m.lock();m.owner(0x70,1,0);m.unlock();m.join();m.destroy()
        elif mode=='deadlock':
            m.wait_mark(0xc0,40);m.lock(0x98)
        else:
            m.wait_mark(0xc0,40)
            m.owner(0x70,1,1)
            if mode.startswith('mixed'):
                m.lwz(3,0xb8);m.imm(4,1);m.imm(5,1);m.imm(6,data+0xd8);m.imm(7,3 if mode=='mixed' else 5);m.sc(85);m.cmp(3,0x8001000b)
                m.expect_dword(0xd8,0);m.unlock();m.join();m.destroy()
                m.lwz(3,0xb8);m.sc(83);m.cmp(3,0)
            elif mode=='timeout':
                m.join();m.owner(0x70,1,0);m.unlock();m.destroy()
            else:
                m.destroy(rc=0x8001000a)
                if mode=='recursive':
                    m.unlock();m.owner(0x70,1,1);m.expect_word(0x7c,0)
                m.unlock()
                m.join()
                if mode!='worker-held-exit':
                    m.owner(0x70,0xffffffff,0);m.expect_dword(0xd0,0x1234)
                    if mode!='reap':m.destroy();m.owner(0x70,0xfffffffe,0)
        m.imm(3,0);m.sc(3);m.finish()
    w=Code(0x900);w.imm(15,data)
    if mode.startswith('priority'):
        w.ld(3,0x68);w.imm(4,data+0xd8+(1 if mode=='priority-bad' else 0));w.sc(48)
        if mode=='priority':
            w.cmp(3,0);w.expect_word(0xd8,1500)
    if mode=='main-held-exit':
        pass
    elif mode=='reverse':
        w.lock();w.owner(0x70,0x1000002,0);w.mark(0xc0);w.wait_mark(0xc4,40);w.owner(0x70,0x1000002,1);w.unlock()
    elif mode=='deadlock':
        w.mutex_create(0x98,0xb0);w.lock(0x98);w.mark(0xc0);w.lock()
    else:
        w.unlock(rc=0x80010009);w.mark(0xc0)
        w.lock(timeout=5 if mode in ('timeout','mixed','mixed-equal') else 0,rc=0x8001000b if mode in ('timeout','mixed-equal') else 0)
        if mode=='timeout':w.owner(0x70,1,0)
        elif mode=='mixed-equal':pass
        else:
            w.owner(0x70,0x1000002,0);w.imm(8,0x1234);w.st(8,0xd0)
            if mode!='worker-held-exit':w.unlock()
    w.imm(3,0x47);w.sc(41);w.finish()
    return bytes(b)

def main():
    import argparse
    from pathlib import Path
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path)
    p.add_argument("--mode",choices=MODES,default="handoff")
    a=p.parse_args()
    a.output.write_bytes(image(a.mode))

if __name__=="__main__":
    main()
