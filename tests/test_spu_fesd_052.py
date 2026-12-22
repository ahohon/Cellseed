#!/usr/bin/env python3
"""Independent exact binary32->binary64 oracle in 2^-149 integer units."""
import random
import subprocess
import sys

ONE=1<<23
FRAC=ONE-1
INF=0x7f800000
SIGN=1<<31
CANONICAL=0x7fc00000
DINF=0x7ff0000000000000
DCANONICAL=0x7ff8000000000000


def extend_single(bits):
    sign=(bits&SIGN)<<32
    mag=bits&(SIGN-1)
    if not mag:
        return sign
    if mag==INF:
        return sign|DINF
    if bits==CANONICAL:
        return DCANONICAL
    exponent,m=divmod(mag,ONE)
    if not 1<=exponent<=254:
        return None
    exact=(ONE+m)<<(exponent-1)
    # Exact value expressed in integer units of the smallest binary32
    # subnormal. Widening 24 bits to 53 bits discards no precision.
    e=exact.bit_length()+873
    shift=exact.bit_length()-53
    if shift<0:
        q=exact<<(-shift)
    else:
        q,rem=divmod(exact,1<<shift)
        assert not rem
    return sign|(e<<52)|(q-(1<<52))


def normal(e,m=0):
    return (e<<23)|m


def vectors():
    rng=random.Random(520108)
    rows=[]
    accepted=0
    ignored=[0,1,0xffffffff,0x7f800001,0xff800001,0x7fc00000,0x80000000]

    def case(a,b,alias=0,mode=0,rb=0,seed=None):
        nonlocal accepted
        r,s=extend_single(a),extend_single(b)
        ok=int(not rb and r is not None and s is not None)
        accepted+=ok
        if not ok:r,s=0,0
        if seed is None:seed=0 if len(rows)%2==0 else rng.getrandbits(30)
        ignore0=ignored[len(rows)%len(ignored)] if len(rows)%2==0 else rng.getrandbits(32)
        ignore1=ignored[(len(rows)+3)%len(ignored)] if len(rows)%2 else rng.getrandbits(32)
        rows.append(" ".join(f"{x:x}" for x in (a,ignore0,b,ignore1,r,s,mode,seed,alias,rb,ok)))

    one=normal(127)
    smallest=normal(1)
    largest=INF-1
    assert extend_single(one)==0x3ff0000000000000
    assert extend_single(smallest)==0x3810000000000000
    assert extend_single(largest)==0x47efffffe0000000
    assert extend_single(SIGN)==0x8000000000000000
    assert extend_single(INF|SIGN)==0xfff0000000000000
    assert extend_single(CANONICAL)==DCANONICAL
    edges=[0,SIGN,one,one|SIGN,one+1,smallest,smallest+1,largest,largest|SIGN,INF,INF|SIGN,CANONICAL]
    specials=[1,FRAC,SIGN|1,SIGN|FRAC,INF+1,INF+(1<<21),CANONICAL|SIGN,CANONICAL+1]
    for x in specials:
        assert extend_single(x) is None
    for a in edges:
        for b in edges+specials:
            for mode in range(16):
                for alias in (0,1):
                    case(a,b,alias,mode);case(b,a,alias,mode)
    for e in range(1,255):
        for fraction in (0,1,FRAC,FRAC-1,1<<22,rng.getrandbits(23)):
            a=normal(e,fraction)
            case(a,a|SIGN,alias=e%2,mode=e%16)
            case(a|SIGN,one,alias=(e+1)%2,mode=(e+7)%16)
    for bit in range(22):
        for sign in (0,SIGN):
            for nan in (INF|(1<<bit)|sign,CANONICAL|(1<<bit)|sign):
                assert extend_single(nan) is None
                case(nan,one);case(one,nan,alias=1)
    for i in range(16000):
        e,f=rng.randint(1,254),rng.randint(1,254)
        case(normal(e,rng.getrandbits(23))|(rng.getrandbits(1)<<31),
             normal(f,rng.getrandbits(23))|(rng.getrandbits(1)<<31),
             alias=i%2,mode=i%16)
    for rb in range(1,128):
        case(one,CANONICAL,rb=rb);case(INF,SIGN,alias=1,rb=rb,mode=15)

    return rows, accepted


def main(path):
    rows, accepted = vectors()
    r=subprocess.run([path],input="\n".join(rows)+"\n",text=True,capture_output=True,timeout=180)
    expected=f"{len(rows)} two-slice FESD instruction vectors; accepted={accepted} rejected={len(rows)-accepted};"
    if r.returncode or r.stderr or not r.stdout.startswith(expected):
        raise SystemExit(f"FESD regression exit {r.returncode}: {r.stderr} {r.stdout}")
    print(r.stdout,end="")


if __name__=="__main__":
    main(sys.argv[1])
