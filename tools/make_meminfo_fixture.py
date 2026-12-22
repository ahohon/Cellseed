#!/usr/bin/env python3
"""Original guest checks the live LV2 page budget before/after an allocation."""
import argparse
from pathlib import Path
import struct

def image(bad=False):
    w=[];fails=[]
    def li(r,n):w.append(0x38000000|r<<21|(n&65535))
    def lis(r,n):w.append(0x3c000000|r<<21|(n&65535))
    def check(r,n):
        w.append(0x2c200000|r<<16|(n&65535));fails.append(len(w));w.append(0)
    def sc(n):li(11,n);w.append(0x44000002)
    def query(available):
        li(3,0x7010 if bad else 0x7004);sc(352);check(3,0)
        for reg,addr,upper in [(8,0x7004,64),(9,0x7008,available)]:
            w.append(0x80000000|reg<<21|addr);lis(7,upper)
            w.append(0x7c000278|reg<<21|10<<16|7<<11);check(10,0)
    query(64)
    lis(3,2);li(4,0x200);li(5,0x700c);sc(348);check(3,0)
    query(62)
    w.append(0x8060700c);sc(349);check(3,0)
    query(64)
    li(3,0);w.append(0x48000008)
    fail=len(w);li(3,7);sc(3)
    for i in fails:w[i]=0x40820000|((fail-i)*4)
    code=struct.pack(f'>{len(w)}I',*w)
    ident=b'\x7fELF\x02\x02\x01\x66'.ljust(16,b'\0')
    h=ident+struct.pack('>HHIQQQIHHHHHH',2,21,1,0x1000,64,0,2,64,56,2,0,0,0)
    def ph(off,va,fs,ms,flags):return struct.pack('>IIQQQQQQ',1,flags,off,va,va,fs,ms,0x100)
    header=h+ph(0x100,0x1000,len(code),len(code),5)+ph(0,0x7000,0,0x14,6)
    return header.ljust(0x100,b'\0')+code

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('output',type=Path);p.add_argument('--short-output',action='store_true')
    a=p.parse_args();a.output.write_bytes(image(a.short_output))
