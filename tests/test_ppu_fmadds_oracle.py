#!/usr/bin/env python3
"""Independent exact bigint single-round fused oracle. Inputs use exact u32
IEEE encodings, promoted to FPR binary64; no host floating arithmetic."""
import itertools
import random
import subprocess
import sys

SIGN=1<<31; MASK=(1<<23)-1; INF=0x7f800000

def promote(x):
    s=(x>>31)<<63; exp=(x>>23)&255; frac=x&MASK
    if exp==255:return s|0x7ff0000000000000|(frac<<29)
    if exp:return s|((exp+896)<<52)|(frac<<29)
    if not frac:return s
    top=frac.bit_length()-1
    return s|((top+874)<<52)|((frac^(1<<top))<<(52-top))

def parts(x):
    mag=x&~SIGN; exponent=mag>>23
    significand=(mag&MASK)|((1<<23) if exponent else 0)
    return (-significand if x&SIGN else significand),(exponent or 1)-150

def oracle(a,c,b,flags):
    if flags&255 or any((x&~SIGN)>=INF for x in (a,c,b)):return 0,flags,0
    sa,ea=parts(a);sc,ec=parts(c);sb,eb=parts(b)
    base=min(ea+ec,eb)
    exact=(sa*sc<<(ea+ec-base))+(sb<<(eb-base))
    if not exact:
        negative=not(sa*sc or sb) and bool((a^c)&SIGN) and bool(b&SIGN)
        result=SIGN if negative else 0; inc=inexact=False; cls=18 if negative else 2
    else:
        negative=exact<0;mag=abs(exact);exponent=mag.bit_length()-1+base
        if not -126<=exponent<=127:return 0,flags,0
        cut=mag.bit_length()-24
        if cut>0:
            q,rem=divmod(mag,1<<cut);half=1<<(cut-1)
            inexact=bool(rem);inc=rem>half or (rem==half and bool(q&1));q+=inc
        else:q=mag<<-cut;inexact=inc=False
        if q==1<<24:q>>=1;exponent+=1
        if exponent>127:return 0,flags,0
        result=(SIGN if negative else 0)|((exponent+127)<<23)|(q&MASK);cls=8 if negative else 4
    status=flags&~0x6007f800
    if flags&0x01f80700:status|=0x20000000
    if inexact:
        if not flags&0x02000000:status|=0x80000000
        status|=0x02000000
    status|=(int(inc)<<18)|(int(inexact)<<17)|(cls<<12)
    return promote(result),status,1

def rows():
    edge=[0,SIGN,1,SIGN|1,MASK,SIGN|MASK,1<<23,SIGN|(1<<23),(1<<23)+1,
          0x3f800000,0xbf800000,0x3f800001,0x3f7fffff,0x3fc00000,0x33800000,0x33000000,
          0x17800000,0x97800000,0x7f7fffff,0xff7fffff,INF,SIGN|INF,INF+1,INF+(1<<22)]
    rng=random.Random(0xed8b433a); states=[0,0x82004000,0xa1004000,0x18078000]
    def line(a,c,b,flags,rt,ra,fc,rb,rc):
        regs={ra:a,fc:c,rb:b};a,c,b=regs[ra],regs[fc],regs[rb]
        res,status,ok=oracle(a,c,b,flags)
        return ' '.join(f'{v:x}' for v in (promote(a),promote(c),promote(b),res,flags,status,ok,rt,ra,fc,rb,rc))+'\n'
    for i,(a,c,b) in enumerate(itertools.product(edge,repeat=3)):
        yield line(a,c,b,states[i%4],(1,2,3,4)[i%4],1,2,3,i%2)
    for i in range(24000):
        if i%2:a,c,b=(rng.getrandbits(32) for _ in range(3))
        else:a,c,b=(rng.choice((126,127,128))<<23|rng.getrandbits(23)|rng.choice((0,SIGN)) for _ in range(3))
        yield line(a,c,b,states[i%4],*[rng.randrange(32) for _ in range(4)],i%2)
    for r in range(32):
        for ra in range(32):yield line(0x3fc00000,0x3f800001,0xbf800000,states[r%4],r,ra,(ra+1)%32,(ra+2)%32,r%2)
    for low in range(1,256):yield line(0x3f800000,0x3f800000,0x3f800000,0x82004000|low,0,1,2,3,low%2)
    # Exact product midpoint, tiny addend nudges below/above it. A binary64
    # intermediate would round to midpoint, then binary32 picks the wrong side.
    a,c,b=0x3fc00000,0x3f800001,0x97800000
    assert oracle(a,c,b,0)[0]==promote(0x3fc00001)
    yield line(a,c,b,0,0,1,2,3,1)
    a,c,b=0x3fc00000,0x3f800003,0x17800000
    assert oracle(a,c,b,0)[0]==promote(0x3fc00005)
    yield line(a,c,b,0,0,1,2,3,1)
    # Genuine witness exact single source encodings from FPR bits.
    a,c,b=(0x3c1de9e7,0x362e9c5b,0xb94fb222)
    assert (promote(a),promote(c),promote(b))==(0x3f83bd3ce0000000,0x3ec5d38b60000000,0xbf29f64440000000)
    yield line(a,c,b,0x82064000,12,11,12,8,0)
    # Non-representable FPR input in each operand, including too tiny and
    # excess precision; must refuse without modifying any guest state.
    for operand in range(3):
        for raw in (1,0x3ff0000000000001,0x7fefffffffffffff,0x3ff0000010000000,0x3690000000000001):
            v=[promote(0x3f800000)]*3;v[operand]=raw
            yield ' '.join(f'{x:x}' for x in (*v,0,0x82004000,0x82004000,0,0,1,2,3,1))+'\n'

if __name__=='__main__':subprocess.run([sys.argv[1],'--single'],input=''.join(rows()),text=True,check=True)
