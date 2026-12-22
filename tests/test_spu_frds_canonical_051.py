#!/usr/bin/env python3
"""Exact positive canonical QNaN narrow class, no propagation loss."""
import random
import subprocess
import sys
from test_spu_frds_049 import round_single, normal, INF, SIGN, FRAC

CANONICAL = 0x7ff8000000000000
SINGLE_CANONICAL = 0x7fc00000


def round_canonical(bits):
    if bits == CANONICAL:
        # Positive canonical quiet input: both sign and zero payload
        # preserved on binary32 narrowing; no additional exception.
        return SINGLE_CANONICAL, 0
    return round_single(bits)


def vectors():
    rng = random.Random(510097)
    rows = []
    accepted = 0

    def case(a, b, alias=0, mode=0, rb=0, seed=None):
        nonlocal accepted
        r, s = round_canonical(a), round_canonical(b)
        ok = int(not mode and not rb and r is not None and s is not None)
        accepted += ok
        if not ok:
            r,s=(0,0),(0,0)
        if seed is None:
            seed=0 if len(rows)%2==0 else rng.getrandbits(30)
        rows.append(" ".join(f"{x:x}" for x in (a,b,r[0],s[0],mode,seed,alias,rb,ok,r[1],s[1])))

    one = normal(1023)
    tie_even = one + (1 << 28)
    over_tie = normal(1150, ((1 << 23)-1) << 29) + (1<<28)
    candidate = [CANONICAL, 0, SIGN, INF, INF|SIGN, one, tie_even, over_tie-1, over_tie, over_tie+1, INF-1]
    rejected = [CANONICAL|SIGN, CANONICAL+1, CANONICAL+(1<<29), CANONICAL+((1<<51)-1),
                INF+1, SIGN|INF|1, INF+(1<<50), 1, SIGN|FRAC, normal(897)-1]
    assert round_canonical(CANONICAL)==(SINGLE_CANONICAL,0)
    for x in rejected:
        assert round_canonical(x) is None
    for other in candidate + rejected:
        for mode in range(16):
            for alias in (0,1):
                case(CANONICAL,other,alias,mode,seed=0)
                case(other,CANONICAL,alias,mode,seed=0x10000000)
    # Every additional payload bit in quiet and signaling NaNs, both signs,
    # each input lane. The canonical quiet case alone is accepted.
    for bit in range(51):
        for sign in (0,SIGN):
            for nan in (INF|(1<<bit)|sign,CANONICAL|(1<<bit)|sign):
                assert round_canonical(nan) is None
                case(CANONICAL,nan);case(nan,CANONICAL,alias=1)
    for rb in range(1,128):
        case(CANONICAL,over_tie,rb=rb)
        case(tie_even,CANONICAL,alias=1,rb=rb)
    for i in range(4096):
        exponent=rng.randint(1,2046)
        other=normal(exponent,rng.getrandbits(52))|(rng.getrandbits(1)<<63)
        case(CANONICAL,other,alias=i%2)
        case(other,CANONICAL,alias=i%2)
    return rows, accepted


def main(path):
    rows, accepted = vectors()
    r=subprocess.run([path],input="\n".join(rows)+"\n",text=True,capture_output=True,timeout=180)
    expected=f"{len(rows)} two-slice FRDS instruction vectors; accepted={accepted} rejected={len(rows)-accepted};"
    if r.returncode or r.stderr or not r.stdout.startswith(expected):
        raise SystemExit(f"FRDS canonical regression exit {r.returncode}: {r.stderr} {r.stdout}")
    print('FRDS canonical QNaN class:',r.stdout,end="")


if __name__=="__main__":
    main(sys.argv[1])
