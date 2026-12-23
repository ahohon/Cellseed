#!/usr/bin/env python3
"""Independent exact bigint oracle for finite binary64 fused multiply-add.
The model intentionally refuses nonfinite inputs, tiny/overflow results and
nondefault FPSCR controls; no host floating arithmetic is used by this oracle.
"""
import itertools
import random
import subprocess
import sys

SIGN = 1 << 63
INF = 0x7ff0000000000000
MASK = (1 << 52) - 1

def parts(x):
    mag = x & (SIGN - 1)
    exponent = mag >> 52
    significand = (mag & MASK) | ((1 << 52) if exponent else 0)
    return (-significand if x & SIGN else significand), (exponent or 1) - 1075

def oracle(a, c, b, flags, width=52, bias=1023):
    if flags & 0xff or any((x & (SIGN - 1)) >= INF for x in (a,c,b)):
        return 0, flags, 0
    sa, ea = parts(a); sc, ec = parts(c); sb, eb = parts(b)
    base = min(ea + ec, eb)
    exact = (sa * sc << (ea+ec-base)) + (sb << (eb-base))
    if not exact:
        neg = not (sa*sc or sb) and bool((a^c)&SIGN) and bool(b&SIGN)
        result = SIGN if neg else 0
        rounded = inexact = False
        classification = 18 if neg else 2
    else:
        neg = exact < 0; mag = abs(exact); exponent = mag.bit_length()-1 + base
        if not -bias+1 <= exponent <= bias:
            return 0, flags, 0
        cut = mag.bit_length()-1-width
        if cut > 0:
            q, remainder = divmod(mag, 1 << cut)
            inexact = remainder != 0
            half = 1 << (cut-1)
            rounded = remainder > half or (remainder == half and q&1 != 0)
            q += rounded
        else:
            q = mag << -cut
            rounded = inexact = False
        if q == 1 << (width+1):
            q >>= 1; exponent += 1
        if exponent > bias:
            return 0, flags, 0
        result = (SIGN if neg else 0) | ((exponent+bias)<<width) | (q & ((1<<width)-1))
        classification = 8 if neg else 4
    status = flags & ~0x6007f800
    if flags & 0x01f80700: status |= 0x20000000
    if inexact:
        if not flags & 0x02000000: status |= 0x80000000
        status |= 0x02000000
    status |= (int(rounded)<<18) | (int(inexact)<<17) | (classification<<12)
    return result, status, 1

def rows():
    edge = [0, SIGN, 1, SIGN|1, MASK, SIGN|MASK, 1<<52, SIGN|(1<<52), (1<<52)+1,
            0x3ff0000000000000,0xbff0000000000000,0x3ff0000000000001,0x3fefffffffffffff,
            0x3ff8000000000000,0x3ca0000000000000,0x3c9000000000000,0x3fb921fb60000000,
            0x400921fb54442d18,0x7fefffffffffffff,0xffefffffffffffff,INF,SIGN|INF,INF+1,INF+(1<<51)]
    rng=random.Random(0xfca083a)
    states=[0,0x82004000,0xa1004000,0x18078000]
    def line(a,c,b,flags,rt,ra,fc,rb,rc):
        values={ra:a,fc:c,rb:b};a,c,b=values[ra],values[fc],values[rb]
        res,status,admit=oracle(a,c,b,flags)
        return ' '.join(f'{x:x}' for x in (a,c,b,res,flags,status,admit,rt,ra,fc,rb,rc))+'\n'
    for i,(a,c,b) in enumerate(itertools.product(edge,repeat=3)):
        yield line(a,c,b,states[i%4],(1,2,3,4)[i%4],1,2,3,i%2)
    for i in range(24000):
        # Broad exponent distribution plus dense adjacent-normal cancellation.
        if i%2:
            a,c,b=(rng.getrandbits(64) for _ in range(3))
        else:
            a,c,b=(rng.choice((0x3fe,0x3ff,0x400))<<52|rng.getrandbits(52)|rng.choice((0,SIGN)) for _ in range(3))
        regs=[rng.randrange(32) for _ in range(4)]
        yield line(a,c,b,states[i%4],*regs,i%2)
    for r in range(32):
        for ra in range(32):
            yield line(0x3ff8000000000000,0x3ff0000000000001,0xbff0000000000000,states[r%4],r,ra,(ra+1)%32,(ra+2)%32,r%2)
    for low in range(1,256):
        yield line(0x3ff0000000000000,0x3ff0000000000000,0x3ff0000000000000,0x82004000|low,0,1,2,3,low%2)
    # Genuine witness and catastrophic product cancellation (fused != split).
    yield line(SIGN,0x400921fb54442d18,0x3fb921fb60000000,0x82004000,0,30,0,1,0)
    yield line(0x3ff0000000000001,0x3feffffffffffffe,0xbff0000000000000,0,0,1,2,3,1)

if __name__ == '__main__':
    subprocess.run([sys.argv[1]],input=''.join(rows()),text=True,check=True)
