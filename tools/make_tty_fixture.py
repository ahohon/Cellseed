#!/usr/bin/env python3
"""Make a self-checking original PPC64 ELF using the public PSL1GHT TTY ABI."""
import argparse
from pathlib import Path
import struct

EXAMPLES={"hello": b"Hello, world!\n", "binary":b'A\0\x1b[31m\n\xff\r\t\\"Z',
          "preview":b'X'*300, "cap":b'Q'*16384}


def image(mode="hello",descriptor=False):
    data=EXAMPLES[mode]
    # Address passes through guest r3/r4/r5/r6, not a host-side print fixture.
    w=[];fails=[]
    def li(r,n):w.append(0x38000000|r<<21|(n&65535))
    def check(r,n):
        w.append(0x2c200000|r<<16|(n&65535))
        fails.append(len(w));w.append(0)
    def write(n):
        li(3,1);li(4,0x2000);li(5,n);li(6,0x7000);li(11,403);w.append(0x44000002)
        check(3,0)
        w.append(0x80e07000) # lwz r7,0x7000(0)
        check(7,n)
    write(len(data))
    if mode=="cap":write(1) # expected model-limit; guest must not reach its exit
    li(3,0);w.append(0x48000008)
    err=len(w);li(3,7);li(11,3);w.append(0x44000002)
    for i in fails:w[i]=0x40820000|((err-i)*4)
    code=struct.pack(f'>{len(w)}I',*w)
    entry=0x1000
    if descriptor:
        pad=(-len(code))%8
        entry+=len(code)+pad
        code+=bytes(pad)+struct.pack('>QQQ',0x1000,0,(0x1000<<32))
    data_off=0x200
    ident=b'\x7fELF\x02\x02\x01\x66'.ljust(16,b'\0')
    h=ident+struct.pack('>HHIQQQIHHHHHH',2,21,1,entry,64,0,1 if descriptor else 2,64,56,3,0,0,0)
    def ph(off,va,fs,ms,flags):return struct.pack('>IIQQQQQQ',1,flags,off,va,va,fs,ms,0x100)
    hdr=h+ph(0x100,0x1000,len(code),len(code),5)+ph(data_off,0x2000,len(data),len(data),4)+ph(0,0x7000,0,8,6)
    return (hdr.ljust(0x100,b'\0')+code).ljust(data_off,b'\0')+data


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("output",type=Path);p.add_argument("--program",choices=EXAMPLES,default="hello")
    p.add_argument("--elf-v1",action="store_true");a=p.parse_args()
    a.output.write_bytes(image(a.program,a.elf_v1))
