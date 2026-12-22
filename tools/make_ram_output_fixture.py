#!/usr/bin/env python3
"""Original direct-entry guest: actual LV2 open/write/close, captured bytes never reach a host file."""
import argparse
from pathlib import Path
import struct
MODES=('ok','close-by-exit','bad-fd','bad-path','bad-flags','bad-output','over-limit','double-open','stale','bad-arg','legacy-cap','cap','cap-over-one')
PAYLOAD=b'A\x00\xff\n"\\Z'
RAMFS_CAPACITY=1024*1024
def image(mode='ok'):
    assert mode in MODES
    base=0x2000;fd=base+64;count=base+72;payload=base+128
    data=bytearray(160);path=b'/app_home/output.txt\0' if mode!='bad-path' else b'/app_home/../output.txt\0'
    data[:len(path)]=path;data[128:128+len(PAYLOAD)]=PAYLOAD
    w=[];fails=[]
    def add(*xs):w.extend(xs)
    def imm(r,n):
        n&=0xffffffff
        if n<32768:add(0x38000000|r<<21|n)
        else:add(0x3c000000|r<<21|(n>>16),0x60000000|r<<21|r<<16|(n&65535))
    def eq(r,small):add(0x2c000000|r<<16|small);fails.append(len(w));add(0)
    def sys(i):imm(11,i);add(0x44000002)
    def opn():
        imm(3,base);imm(4,0x242 if mode=='bad-flags' else 0x241)
        imm(5,0x1000 if mode=='bad-output' else fd);imm(6,0o666);imm(7,7 if mode=='bad-arg' else 0);imm(8,0);sys(801)
    def wr(src,n):
        imm(3,99 if mode=='bad-fd' else 3);imm(4,src);imm(5,n);imm(6,count);sys(803)
    def err(tail):add(0x6c688001,0x69080000|tail);eq(8,0)
    opn()
    if mode=='bad-output':err(0xd)
    else:
        eq(3,0);imm(16,fd);add(0x81d00000);eq(14,3)
        if mode=='double-open':opn()
        wr(payload,RAMFS_CAPACITY+1 if mode=='over-limit' else len(PAYLOAD))
        if mode=='bad-fd':err(0x2a)
        else:
            eq(3,0);imm(16,count);add(0xe9100000);eq(8,len(PAYLOAD))
            if mode in ('legacy-cap','cap','cap-over-one'):
                # Additional large source is bona fide high guest RAM via sys_memory_allocate.
                length=256*1024 if mode=='legacy-cap' else RAMFS_CAPACITY
                imm(3,length);imm(4,0x200);imm(5,fd+16);sys(348);eq(3,0)
                imm(3,3);imm(8,fd+16);add(0x80880000);imm(5,length-len(PAYLOAD));imm(6,count);sys(803);eq(3,0)
                if mode=='cap-over-one':wr(payload,1)
            else:
                wr(payload+2,2);eq(3,0)
        if mode!='close-by-exit':
            imm(3,3);sys(804);eq(3,0)
        if mode=='stale':wr(payload,2);err(0x2a)
    add(0x38600000,0x48000008)
    fail=len(w);add(0x38600009,0x39600003,0x44000002)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    code=struct.pack('>'+str(len(w))+'I',*w);assert len(code)<0x500
    ident=b'\x7fELF\x02\x02\x01'.ljust(16,b'\0')
    h=ident+struct.pack('>HHIQQQIHHHHHH',2,21,1,0x1000,64,0,2,64,56,2,0,0,0)
    h+=struct.pack('>IIQQQQQQ',1,5,0x100,0x1000,0x1000,len(code),len(code),0x100)
    h+=struct.pack('>IIQQQQQQ',1,6,0x600,base,base,len(data),0x1000,0x100)
    return (h.ljust(0x100,b'\0')+code).ljust(0x600,b'\0')+data
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('output',type=Path)
    p.add_argument('--mode',choices=MODES,default='ok');a=p.parse_args();a.output.write_bytes(image(a.mode))
