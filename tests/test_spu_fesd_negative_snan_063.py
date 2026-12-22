#!/usr/bin/env python3
"""Independent exact integer oracle of six distinct FESD policies."""
import random
import subprocess
import sys
from test_spu_fesd_052 import extend_single, DCANONICAL

def oracle(bits,policy):
    strict=extend_single(bits)
    if strict is not None:return strict,0
    exponent=(bits//(1<<23))%256
    fraction=bits%(1<<23)
    positive=bits<1<<31
    quiet=fraction>>22
    payload=fraction%(1<<22)
    if exponent==255:
        if positive and payload:
            if policy>=1 and quiet:return DCANONICAL,0x200
            if policy>=2 and not quiet:return DCANONICAL,0x600
        elif not positive:
            if quiet:
                if policy>=3 and payload:return DCANONICAL,0x200
                if policy>=4 and not payload:return DCANONICAL,0
            elif payload and policy==5:return DCANONICAL,0x600
    return None,0

def vectors():
    rng=random.Random(630108);rows=[];accepted=0
    def add(a,b,policy,mode,alias,rb=0,seed=None):
        nonlocal accepted
        r,n0=oracle(a,policy);s,n1=oracle(b,policy)
        ok=int(not rb and r is not None and s is not None)
        accepted+=ok
        if not ok:r,s,n0,n1=0,0,0,0
        if seed is None:seed=(0,0x200,0x400,0x600,0x200<<14,0x400<<14,0x600<<14,0x3f07|(0x3f07<<14),rng.getrandbits(30))[len(rows)%9]
        fields=(a,rng.getrandbits(32),b,rng.getrandbits(32),r,s,mode,seed,alias,rb,ok,policy,n0,n1)
        rows.append(' '.join(f'{v:x}' for v in fields))
    snan=[0xff800001,0xff800002,0xffa00000,0xffbffffe,0xffbfffff]
    snan +=[0xff800000|(1<<i) for i in range(22)]
    snan +=[0xff800000|((1<<22)-1-(1<<i)) for i in range(22)]
    edges=[0,0x80000000,0x3f800000,0xbf800000,0x00800000,0x7f7fffff,
           0x7f800000,0xff800000,0x7fc00000,0x7fc00001,0x7fffffff,0xffc00000,0xffc00001,0xffffffff,
           0xff800001,0xffbfffff,0x7f800001,0x7fbfffff,1,0x807fffff]
    for q in snan:
        for edge in edges+snan[::8]:
            for policy in range(6):
                for mode in range(16):
                    for alias in (0,1):
                        add(q,edge,policy,mode,alias);add(edge,q,policy,mode,alias)
    for i in range(10000):
        a=0xff800000|rng.randrange(1,1<<22)
        b=rng.choice(edges) if i%2 else 0xff800000|rng.randrange(1,1<<22)
        add(a,b,i%6,i%16,(i//2)%2);add(b,a,(i+1)%6,i%16,(i//2)%2)
    for rb in range(1,128):
        for profile in range(6):add(snan[0],snan[-1],profile,rb%16,rb%2,rb=rb)
    return rows,accepted

def main(path):
    rows,accepted=vectors()
    r=subprocess.run([path],input='\n'.join(rows)+'\n',text=True,capture_output=True,timeout=300)
    prefix=f'{len(rows)} six-profile two-slice FESD negative-SNaN instruction vectors; accepted={accepted} rejected={len(rows)-accepted};'
    if r.returncode or r.stderr or not r.stdout.startswith(prefix):raise ValueError(f'negative FESD SNaN mismatch: {r.stdout}{r.stderr}')
    print(r.stdout.strip())
if __name__=='__main__':main(sys.argv[1])
