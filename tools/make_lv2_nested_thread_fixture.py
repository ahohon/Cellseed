#!/usr/bin/env python3
"""Owned actual main -> worker -> nested joinable 4KiB PPU ELF."""
import struct
from make_lv2_thread_pair_fixture import image as thread_image
MODES=('normal','early-exit','nested-fault','bad-descriptor','detached','foreign-join','parent-early-exit','third-level','sibling','join-output','nested-foreign-join','stack-fault','flag-wake','mutex-transfer','flag-two-refuse')
def image(mode='normal'):
    assert mode in MODES
    b=bytearray(thread_image());old_ph=0xd00;new_ph=0x1d00;prog=0x18000;data=0x23000
    headers=bytes(b[old_ph:old_ph+5*56]);b.extend(bytes(new_ph+len(headers)-len(b)));b[old_ph:new_ph]=bytes(new_ph-old_ph);b[new_ph:new_ph+len(headers)]=headers
    def put(off,fmt,*v):struct.pack_into('>'+fmt,b,off,*v)
    put(32,'Q',new_ph);put(new_ph+3*56+32,'QQ',0x1500,0x1500)
    put(0x500+64+16,'QQQ',prog,0x800,0x1500);put(new_ph+56+32,'Q',0xe8)
    put(0x370,'QQII',0x1111222233334444,0xaaaabbbbccccdddd,prog+0xd00,0x357c)
    b[0x388:0x390]=b'nested\0\0'
    put(0x390,'QQQQQ',0x1111222233335555,0,0x777788889999aaaa,0,0x1122112211221122)
    if mode.startswith('flag-'):
        put(0x3b8,'IIQIIQ',2,0x200,0,0,0x20000,0x4e455354464c4147)
        put(0x3d8,'IIQ',0xdeadbeef,0,0x9988776655443322)
    if mode=='mutex-transfer':
        put(0x16c+6,'H',5);put(0x1dc,'IIII',0x2f85c0ef,0x1573dc3f,0x1bc200f4,0xc3476d0c)
        put(0x30c,'IIII',prog+0x1100,prog+0x1140,prog+0x1180,prog+0x11c0)
        put(0x500+5*64+32,'Q',28);put(0x500+4*64+32,'Q',28)
        put(0x3b8,'IIIIII',0xaabbccdd,0x12345678,0xdeadbeef,0xbadf00d,0x11221122,0xcafef00d)
        put(0x3d0,'IIQ',2,0x20,0x4e4553544d555458);put(0x3e0,'I',0)
        for i,slot in enumerate((0x300c,0x3010,0x3014,0x3018)):
            words=[0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,0x3d600002,0x816b0000|slot,0x818b0000,0x804b0004,0x7d8903a6,0x4e800421,0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020]
            put(0x1900+0x40*i,f'{len(words)}I',*words)
    def branch(origin,target,link=False):return 0x48000000|((target-origin)&0x03fffffc)|int(link)
    for start,old,new in ((0x380,0,0x500),(0x400,0x180,0x900)):
        matches=[i for i in range(start,start+0x80,4) if struct.unpack_from('>I',b,0x800+i)[0]==branch(i,old)]
        assert len(matches)==1
        put(0x800+matches[0],'I',branch(matches[0],new))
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
        def call(self,target):self.add(branch(self.start+len(self.w)*4,target,True))
        def sc(self,n):self.imm(11,n);self.add(0x44000002)
        def expect(self,off,value,ra=15):self.ld(8,off,ra);self.cmp(8,value)
        def tls(self,a,b):self.expect(-0x7000,a,13);self.expect(-0x6ff8,b,13)
        def set_tls(self,a,b):
            self.imm(8,a);self.st(8,-0x7000,13);self.imm(8,b);self.st(8,-0x6ff8,13)
        def spawn(self,nested=False,out=None,desc=None,flags=1):
            self.imm(3,data+(out if out is not None else (0x70 if nested else 0x20)))
            self.imm(4,data+(desc if desc is not None else (0x80 if nested else 0x38)))
            self.imm(5,0x50 if nested else 0x42);self.imm(6,1500);self.imm(7,4096);self.imm(8,flags);self.imm(9,data+(0x88 if nested else 0x40));self.call(0x100);self.cmp(3,0)
        def flag_create(self):
            self.imm(3,data+0xd8);self.imm(4,data+0xb8);self.imm(5,0);self.sc(82);self.cmp(3,0)
        def flag_wait(self,stack=False):
            self.lwz(3,0xd8);self.imm(4,1);self.imm(5,0x12)
            if stack:self.add(0x38c10028)
            else:self.imm(6,data+0xe0)
            self.imm(7,0);self.sc(85);self.cmp(3,0)
        def flag_destroy(self):
            self.lwz(3,0xd8);self.sc(83);self.cmp(3,0)
        def mutex(self,op,arg=0):
            self.imm(3,data+0xb8);self.imm(4,arg);self.call(0x1100+0x40*op);self.cmp(3,0)
        def owner(self,tid,waiters):
            self.lwz(8,0xb8);self.cmp(8,tid);self.lwz(8,0xbc);self.cmp(8,waiters)
        def finish(self):
            fail=len(self.w);self.add(0)
            for i in self.fail:self.w[i]=0x40820000|((fail-i)*4)
            assert len(self.w)*4<0x400,(mode,len(self.w))
            put(0x800+self.start,f'{len(self.w)}I',*self.w)
    m=Code(0x500);m.imm(15,data)
    m.tls(0x1234,0);m.set_tls(0x1111,0x3333)
    if mode=='flag-two-refuse':m.flag_create()
    m.spawn()
    if mode=='flag-two-refuse':m.flag_wait()
    elif mode=='foreign-join':
        m.imm(9,0x1000003);loop=len(m.w);m.lwz(8,0x74);m.add(0x7c084800,0x40820000|((loop-len(m.w)-1)*4&65535))
        m.ld(3,0x70);m.imm(4,data+0x28);m.sc(44)
    else:
        m.ld(3,0x20);m.imm(4,data+0x28);m.sc(44);m.cmp(3,0);m.expect(0x28,0x47)
        m.expect(0x78,0x55);m.expect(0x98,0x5555);m.tls(0x1111,0x3333);m.imm(3,0);m.sc(3)
    m.finish()
    w=Code(0x900);w.imm(15,data);w.cmp(3,0x42);w.cmp(2,0x2468);w.tls(0x1234,0);w.set_tls(0x2222,0x4444)
    w.add(0xf821ff81);w.imm(8,0x1234);w.st(8,0x20,1) # actual parent stack result
    if mode.startswith('flag-'):
        w.st(8,0x28,1)
        if mode=='flag-two-refuse':
            w.flag_wait(stack=True)
        else:w.flag_create()
    if mode=='mutex-transfer':
        w.mutex(0,data+0xd0);w.mutex(1);w.owner(0x1000002,0)
    w.spawn(True,desc=0x98 if mode=='bad-descriptor' else None,flags=0 if mode=='detached' else 1)
    if mode=='parent-early-exit':
        w.imm(3,0x47);w.sc(41)
    elif mode=='sibling':
        w.spawn(True,out=0xa0)
    else:
        if mode=='flag-wake':w.flag_wait(stack=True);w.expect(0x28,1,1)
        if mode=='mutex-transfer':
            loop=len(w.w);w.lwz(8,0xe0);w.add(0x2c280001);w.add(0x40820000|((loop-len(w.w))*4&65535))
            w.add(*([0x60000000]*40));w.owner(0x1000002,1);w.mutex(2)
        if mode=='early-exit':w.add(*([0x60000000]*150))
        w.ld(3,0x70)
        if mode=='join-output':w.imm(4,0xd0112008) # second actual stack, would be reaped
        else:w.add(0x38810020) # addi r4,r1,0x20
        w.sc(44);w.cmp(3,0);w.expect(0x20,0x55,1);w.ld(8,0x20,1);w.st(8,0x78)
        w.tls(0x2222,0x4444);w.expect(0x98,0x5555)
        if mode=='flag-wake':w.flag_destroy()
        if mode=='mutex-transfer':w.mutex(3)
        w.add(0x38210080,mr(3,14),0x38630005);w.sc(41)
    w.finish()
    n=Code(0xd00);n.imm(15,data);n.cmp(3,0x50);n.cmp(2,0x357c);n.add(mr(14,3))
    n.tls(0x1234,0);n.set_tls(0x5555,0x6666)
    n.imm(3,data+0x90);n.call(0x340);n.cmp(3,0);n.expect(0x90,0x1000003)
    n.ld(3,0x90);n.imm(4,data+0xb0);n.sc(48);n.cmp(3,0);n.lwz(8,0xb0);n.cmp(8,1500)
    n.add(0xf821ffc1);n.st(14,0x10,1);n.expect(0x10,0x50,1);n.add(0x38210040)
    n.imm(8,0x5555);n.st(8,0x98)
    if mode=='flag-wake':
        n.lwz(3,0xd8);n.imm(4,1);n.sc(87);n.cmp(3,0)
    if mode=='mutex-transfer':
        n.imm(8,1);n.add(0x910f00e0);n.mutex(1);n.owner(0x1000003,0);n.mutex(2)
    if mode=='third-level':n.spawn(True,out=0xa0)
    elif mode=='nested-foreign-join':n.ld(3,0x20);n.imm(4,data+0xa0);n.sc(44)
    elif mode=='stack-fault':
        n.imm(12,0xd0111ffc);n.st(8,0,12) # actual nested lower guard
    else:
        n.add(*([0x60000000]*12 if mode=='early-exit' else [0x60000000]*40))
        if mode=='nested-fault':n.add(0)
        else:n.add(mr(3,14),0x38630005);n.sc(41)
    n.finish()
    return bytes(b)

if __name__=='__main__':
    import argparse
    from pathlib import Path
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('output',type=Path)
    p.add_argument('--mode',choices=MODES,default='normal')
    a=p.parse_args()
    a.output.write_bytes(image(a.mode))
