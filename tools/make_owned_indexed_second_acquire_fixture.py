#!/usr/bin/env python3
"""Authored PPC guest, using only pinned public read-only shader/FIFO/data witnesses.
Not an original/rebuilt ELF; does not embed expected output or protected content.
"""
import argparse
import hashlib
import struct
from pathlib import Path

INPUTS=(
    ('sphere-vertices.bin','9e46db39e73bc53ed0ad193dcf01ed1c7cebdbabf002fcead98084bc7de642b8',0xcee49300),
    ('sphere-indices.bin','c2ea30cfca8dee0a96b47a25e8524209548326f4c9d17c6e10e9cc8cca105edb',0xcee46280),
    ('donut-vertices.bin','81640f4bad285a4308744136275f619ba9e69fb1bf71a6c49b267e261666c893',0xcee39600),
    ('donut-indices.bin','86631bfc36bac3f81d98dcb5dda59af59a0596a78b5fbb35838348ef0b6e74c6',0xcee36580),
    ('fragment-guest.bin','4ccd799656b4afdc8b90f8756245c2e0c066d246a8dc5d58710c9a8da712a8f3',0xcee72c80),
    ('texture-guest.bin','7e3b3a3093c47e257be5d0e5e3f02c0e248f101d6571c8669d7695283b56391a',0xcee62c00),
    ('font-fragment-guest.bin','a4f447bd421aa70d1a0e210249d155579234cc5445fa2db6799fa06c4edb9858',0xcee62b80),
    ('font-texture-guest.bin','78dab15217034321e1d0439e46e17d1a8b2c512a43999d5590eff20cd01b4347',0xcee5eb00),
    ('font-position-guest.bin','8e22ccfae51bbd15c980abede774c934db2ff4d5a9d742bb872b8ceee875ecdc',0xcee5ba80),
    ('font-uv-guest.bin','cdb9c569b0d76be2949438548c096859e3ad2e5729232d615bbea3fe0bf4cca0',0xcee59a00),
    ('font-color-guest.bin','0e35a7a9ddfed7023ceb2df2dd704bdab0808c5645632f63abe4986fe5e16980',0xcee55980),
)
FIRST=('actual-second-fifo.bin','af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693')
SECOND=('actual-fourth-fifo.bin','83dd0324b0d1340e28fa23213add6cf6bfa6d9f588b2b3442b7e6390fee04ee5')
THIRD_QUEUE=('observed-next-fifo.bin','56e001f896bb5bd0d8f4a839e42b85efc92c5563ac63a3c905cdefd8de07270c')
def pinned(directory,name,sha):
    raw=(directory/name).read_bytes()
    if hashlib.sha256(raw).hexdigest()!=sha:raise ValueError(f'wrong public witness identity: {name}')
    return raw

def image(directory,omit_owned_label_init=False):
    # Authored compact entry metadata, real validated sparse RW reservation
    # output, file-backed TLS, and true FStub table with two named libraries.
    text,ram,high,blob_va=0x10000,0x20000,0x10000000,0x30000
    code=0x11000;wrapper_base=0x10800
    gcm=(0x15bae46b,0xa547adde,0xe315a0b2,0xa53d12ae,0xf80196c1,0xb2e761d4,0xdc09357e,0x983fb9aa,0x72a577ce)
    mmapper=(0xb257540b,)
    all_nids=gcm+mmapper
    blob=bytearray();transfers=[]
    def datum(dest,raw):
        assert len(raw) and len(raw)%4==0
        src=blob_va+len(blob);blob.extend(raw);transfers.append((src,dest,len(raw)));return transfers[-1]
    for name,pin,dest in INPUTS:datum(dest,pinned(directory,name,pin))
    first=pinned(directory,*FIRST);second=pinned(directory,*SECOND);third_queue=pinned(directory,*THIRD_QUEUE)
    assert len(first)==815*4 and len(second)==len(third_queue)==777*4
    assert second[:12]==third_queue[:12]==struct.pack('>III',0x80064,0x10,0)
    idle=datum(0x20101000,struct.pack('>12I',0x41d6c,0xff0,0x41d70,0x10000,0x40064,0xff0,0x40068,1,0x41d6c,0xff0,0x41d70,0x20000))
    d0=datum(0x20101030,first)
    # SDK wait import authors the acquire words itself; don't recreate them.
    d1=datum(0x20101d10,second[12:])
    d2=datum(0x2010294c,third_queue[12:])
    data=bytearray(0x20000);data.extend(blob)
    def put(off,fmt,*vals):struct.pack_into('>'+fmt,data,off,*vals)
    data[:16]=b'\x7fELF\x02\x02\x01\x66'.ljust(16,b'\0')
    put(16,'HHIQQQIHHHHHH',2,21,1,ram+0x40,64,0,0,64,56,6,0,0,0)
    def ph(i,t,f,o,v,fs,ms,al):put(64+56*i,'IIQQQQQQ',t,f,o,v,v,fs,ms,al)
    ph(0,1,5,0,text,0x4000,0x4000,0x1000)
    ph(1,1,6,0x4000,ram,0x1000,0x1000,0x1000)
    ph(2,1,0x00600006,0x10000,high,0x1000,0x1000,0x10000)
    ph(3,1,4,0x20000,blob_va,len(blob),len(blob),0x1000)
    ph(4,7,4,0x4080,ram+0x80,4,0x780,16)
    ph(5,0x60000002,0,0x200,text+0x200,64,64,4)
    put(0x4040,'II',code,ram);put(0x4080,'I',0x55)
    first_rec=0x300
    put(0x200,'16I',64,0x1b434cec,4,0x400001,text+first_rec,text+first_rec,text+first_rec,text+first_rec+88,0x01010000,0,0,0,0,0,0,0)
    def rec(off,nameoff,nidoff,slot,nids):
        put(off,'IHH9I',0x2c000001,9,len(nids),0,0,text+nameoff,text+nidoff,ram+slot,0,0,0,0)
        put(nidoff,f'{len(nids)}I',*nids)
    rec(first_rec,0x380,0x400,0,gcm)
    rec(first_rec+44,0x390,0x440,4*len(gcm),mmapper)
    data[0x380:0x38b]=b'cellGcmSys\0';data[0x390:0x39e]=b'sysPrxForUser\0'
    for i in range(len(all_nids)):
        va=wrapper_base+64*i;slot=ram+4*i
        put(0x4000+4*i,'I',va)
        # Authored ordinary PPC ABI wrapper: save LR/TOC, read linked slot,
        # branch to actual import, restore stack and caller registers.
        thunk=(0x7d4802a6,0xf821ffc1,0xf9410010,0xf8410018,
               0x3d200000|((slot+0x8000)>>16),0x81290000|(slot&0xffff),
               0x81890000,0x80490004,0x7d8903a6,0x4e800421,
               0xe8410018,0xe9410010,0x38210040,0x7d4803a6,0x4e800020)
        put(va-text,f'{len(thunk)}I',*thunk)
    w=[];fails=[]
    def add(*a):w.extend(a)
    def imm(r,n):
        n&=0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def addi(d,a,n):add(0x38000000|d<<21|a<<16|(n&65535))
    def stw(d,a,o=0):add(0x90000000|d<<21|a<<16|(o&65535))
    def lwz(d,a,o=0):add(0x80000000|d<<21|a<<16|(o&65535))
    def eq(r,n):add(0x2c000000|r<<16|(n&0xffff));fails.append(len(w));add(0)
    def same(a,b):add(0x7c000278|a<<21|10<<16|b<<11);eq(10,0)
    def word(r,n):imm(17,n);same(r,17)
    def call(i):add(0x48000001|((wrapper_base+i*64-code-len(w)*4)&0x03fffffc))
    def args(*a):
        for r,n in enumerate(a,3):imm(r,n)
    def sys(n):imm(11,n);add(0x44000002)
    def copy(triple):
        src,dest,size=triple;imm(25,src);imm(26,dest)
        # PPC64 LIS sign extends high 32-bit EA; canonicalize through owned
        # guest scratch word, exactly as existing authored fixture.
        stw(26,14,0);lwz(26,14,0);imm(27,size//4);at=len(w)
        lwz(28,25);stw(28,26);addi(25,25,4);addi(26,26,4);addi(27,27,-1);add(0x2c1b0000)
        add(0x40820000|((at-len(w))*4&0xfffc))
    def current(io):imm(18,0x20100000+io);stw(18,15,8)
    def publish(io,set_current=True):
        if set_current:current(io)
        add(0x7c0004ac);imm(18,io);stw(18,21)
        lwz(16,21,4);word(16,io)
    def append_restore(io):
        imm(19,0x20100000+io)
        for i,v in enumerate((0x40a74,1,0x40310,0)):imm(18,v);stw(18,19,i*4)
        current(io+16)
    # Three real owned mapping operations, no host staging of guest memory.
    imm(14,ram+0x840);addi(29,1,-0x80)
    args(0x10000000,0x40f,0,high);sys(330);eq(3,0)
    imm(19,high);lwz(20,19);word(20,0x20000000)
    for j in range(2):
        args(0x100000,0x400);addi(5,29,j*8);call(9);eq(3,0)
        lwz(22,29,j*8);word(22,0x08000001+j)
        imm(3,0x20000000);addi(4,22,0);imm(5,0x40000);addi(6,29,j*8+4);sys(337);eq(3,0)
        lwz(20,29,j*8+4);word(20,0x20000000+0x100000*j)
    args(ram+0x820,0x10000,0x100000);addi(6,20,0);call(0);eq(3,0)
    imm(19,ram+0x820);lwz(15,19);word(15,0x60000000)
    call(1);addi(21,3,0);word(21,0x60100040)
    args(ram+0x800);call(2);imm(19,ram+0x800);lwz(16,19);word(16,0xc0000000)
    for i,off in enumerate((0xf57afc0,0xf1f6f80)):
        args(i,off,5120,1280,720);call(3);eq(3,0)
    args(1);call(4);addi(20,3,0);word(20,0x60300010)
    for j,v in enumerate((0x1337c0d3,0x1337babe,0x1337beef,0x1337f001)):imm(18,v);stw(18,20,j*4)
    # Initialize the caller-owned backend label through actual guest query
    # and STW, as the pinned public debugfont renderer initializes its slot
    # 254. Fresh modeled labels otherwise retain the marker; the omitted
    # control must not become a valid second logical event.
    if not omit_owned_label_init:
        args(254);call(4);addi(20,3,0);word(20,0x60300fe0);imm(18,0);stw(18,20)
    for tr in transfers[:len(INPUTS)]:copy(tr)
    copy(idle);publish(0x1030)
    copy(d0);publish(0x1cec)
    call(5);append_restore(0x1cec);addi(3,15,0);imm(4,0);call(6);eq(3,0)
    publish(0x1d04,False);addi(3,15,0);call(7)
    # The caller-selected first logical event may occur after the actual
    # wait import. The second PUT contains that wait and the witnessed suffix.
    copy(d1);publish(0x2928)
    call(8);eq(3,0);call(5);append_restore(0x2928);addi(3,15,0);imm(4,1);call(6);eq(3,0)
    publish(0x2940,False);addi(3,15,0);call(7)
    # Separate diagnostic observes explicit second logical event after actual wait.
    # The guest copies only the witnessed suffix, then executes its actual PUT.
    copy(d2);publish(0x3564)
    imm(3,0);add(0x48000008);fail=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((fail-i)*4&0xfffc)
    assert code-text+len(w)*4<=0x4000,len(w)*4
    put(code-text,f'{len(w)}I',*w)
    return bytes(data)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('witness_dir',type=Path);p.add_argument('output',type=Path);p.add_argument('--omit-owned-label-init',action='store_true');a=p.parse_args();a.output.write_bytes(image(a.witness_dir,a.omit_owned_label_init))
