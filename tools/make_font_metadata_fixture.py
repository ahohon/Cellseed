#!/usr/bin/env python3
"""Authored open-homebrew font metadata guest: reads pinned external inputs,
executes CPU copies and a complete explicit own FIFO PUT. Never edits the
original ELF, never commits an original prefix, never embeds output pixels."""
import argparse,struct,hashlib
from pathlib import Path
from make_gcm_first_segment_fixture import image as base

def pinned(path,digest):
    b=path.read_bytes();assert hashlib.sha256(b).hexdigest()==digest,path;return b

def image(a):
    fifo=pinned(a.fifo,'af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693')
    mesh=pinned(a.vertices,'9e46db39e73bc53ed0ad193dcf01ed1c7cebdbabf002fcead98084bc7de642b8')
    idx=pinned(a.indices,'c2ea30cfca8dee0a96b47a25e8524209548326f4c9d17c6e10e9cc8cca105edb')
    donut=pinned(a.donut_vertices,'81640f4bad285a4308744136275f619ba9e69fb1bf71a6c49b267e261666c893')
    didx=pinned(a.donut_indices,'86631bfc36bac3f81d98dcb5dda59af59a0596a78b5fbb35838348ef0b6e74c6')
    fp=pinned(a.fragment,'4ccd799656b4afdc8b90f8756245c2e0c066d246a8dc5d58710c9a8da712a8f3')
    tex=pinned(a.texture,'7e3b3a3093c47e257be5d0e5e3f02c0e248f101d6571c8669d7695283b56391a')
    ffp=pinned(a.font_fragment,'a4f447bd421aa70d1a0e210249d155579234cc5445fa2db6799fa06c4edb9858')
    atlas=pinned(a.font_texture,'78dab15217034321e1d0439e46e17d1a8b2c512a43999d5590eff20cd01b4347')
    pos=pinned(a.font_position,'8e22ccfae51bbd15c980abede774c934db2ff4d5a9d742bb872b8ceee875ecdc')
    uv=pinned(a.font_uv,'cdb9c569b0d76be2949438548c096859e3ad2e5729232d615bbea3fe0bf4cca0')
    col=pinned(a.font_color,'0e35a7a9ddfed7023ceb2df2dd704bdab0808c5645632f63abe4986fe5e16980')
    # Authored complete *new* font metadata FIFO using actual licensed input
    # commands; explicit disabled toggles absent from original default.
    toggles=struct.pack('>12I',0x4183c,0,0x40310,0,0x40304,0,0x40374,0,0x40348,0,0x40328,0)
    if a.mode=='reference-three':toggles=b''
    # Toggling state before BEGIN must not interrupt index lookahead grammar;
    # instead insert toggles before the index descriptor and invalidate.
    q=fifo[:0x1698-0x1030]+toggles+fifo[0x1698-0x1030:0x1cbc-0x1030]+struct.pack('>2I',0x40050,0x11223344)
    # New authored malformed variants, controlled actual packet offsets.
    def mutate(io,v):
        nonlocal q
        at=io-0x1030+len(toggles);q=q[:at]+struct.pack('>I',v)+q[at+4:]
    bad={'bad-blend':(0x1b90,0x03010301),'bad-equation':(0x1b9c,0x800a800a),'bad-logic':(0x1bac,1),'bad-depth':(0x1bb4,1),
         'bad-format':(0x1c30,0x1a229),'bad-pitch':(0x1c48,0x10007c),'bad-fp-control':(0x1c24,0x01000440),
         'bad-color':(0x1c88,0x1044),'bad-count':(0x1cb0,0x0e000000),'alias-vertex':(0x1c90,0xee62b80)}
    if a.mode in bad:mutate(*bad[a.mode])
    if a.mode=='late-tail':q+=struct.pack('>2I',0x4abcd,0)
    # Valid state and clear packet encodings deliberately placed after
    # their supported ordered boundary, not a malformed header.
    if a.mode=='tail-state':q+=struct.pack('>2I',0x41740,0xc32)
    if a.mode=='between-clear':
        at=0x1728-0x1030+len(toggles);q=q[:at]+struct.pack('>2I',0x41d94,0xf3)+q[at:]
    if a.mode=='late-input':col=col[:-1]+bytes([col[-1]^1])
    if a.mode=='two-only':q=q[:0x1b8c-0x1030+len(toggles)]+struct.pack('>2I',0x40050,0x11223344)
    b=bytearray(base());struct.pack_into('>IIIII',b,0x1d0,0x15bae46b,0xa547adde,0xe315a0b2,0x21ac3697,0x21397818)
    blob=mesh+idx+donut+didx+fp+tex+ffp+atlas+pos+uv+col+q
    b.extend(bytes(0x2000-len(b)));b.extend(blob)
    ph=0x1200;struct.pack_into('>H',b,56,6);struct.pack_into('>IIQQQQQQ',b,ph+5*56,1,4,0x2000,0x30000,0x30000,len(blob),len(blob),0x1000)
    w=[];fails=[]
    def add(*a):w.extend(a)
    def imm(r,n):
        n&=0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def eq(r,n):add(0x2c000000|r<<16|(n&65535));fails.append(len(w));add(0)
    def call(i):add(0x48000001|((0x500+i*64-len(w)*4)&0x03fffffc))
    def args(*args):
        for r,n in enumerate(args,3):imm(r,n)
    def sys(n):imm(11,n);add(0x44000002)
    def copy(src,dst,n,reg=False):
        assert n%4==0;imm(25,src)
        if reg:add(0x3b500000) # addi r26,r16,0; actual mapped FIFO pointer
        else:imm(26,dst);add(0x934e0040,0x834e0040) # zero-extend high local EA via own guest stack slot
        imm(27,n//4);at=len(w)
        add(0x83990000,0x939a0000,0x3b390004,0x3b5a0004,0x3b7bffff,0x2c1b0000)
        add(0x40820000|((at-len(w))*4&0xfffc))
    imm(14,0x23040);args(0x100000,0x400,0x23040);sys(348);eq(3,0)
    args(0x23044,0x10000,0x100000);add(0x80ce0000);call(0);eq(3,0)
    add(0x81ee0004,0x820f0008);call(1);add(0x3aa30000)
    imm(22,0xc0000000);add(0x92ce0008,0x82ce0008)
    src=0x30000
    for dst,data in ((0xcee49300,mesh),(0xcee46280,idx),(0xcee39600,donut),(0xcee36580,didx),(0xcee72c80,fp),(0xcee62c00,tex),(0xcee62b80,ffp),(0xcee5eb00,atlas),(0xcee5ba80,pos),(0xcee59a00,uv),(0xcee55980,col)):
        copy(src,dst,len(data));src+=len(data)
    copy(src,0,len(q),True)
    add(0x3a300000|len(q),0x922f0008,0x7c0004ac);imm(18,0x1000+len(q));add(0x92550000)
    imm(3,0);add(0x48000008);failed=len(w);imm(3,9);sys(3)
    for i in fails:w[i]=0x40820000|((failed-i)*4)
    assert len(w)*4<0x500,len(w)*4
    struct.pack_into('>'+'I'*len(w),b,0x800,*w);return bytes(b)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path);p.add_argument('--mode',choices=('valid','bad-blend','bad-equation','bad-logic','bad-depth','bad-format','bad-pitch','bad-fp-control','bad-color','bad-count','alias-vertex','two-only','late-tail','late-input','tail-state','between-clear','reference-three'),default='valid');
    for n in ('fifo','vertices','indices','fragment','texture'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--donut-vertices',type=Path,required=True);p.add_argument('--donut-indices',type=Path,required=True)
    for n in ('font-fragment','font-texture','font-position','font-uv','font-color'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();a.output.write_bytes(image(a))
