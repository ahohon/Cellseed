#!/usr/bin/env python3
"""Independent exact binary64->binary32 oracle in 2^-1074 integer units."""
import random
import subprocess
import sys

ONE = 1 << 52
FRAC = ONE - 1
INF = 0x7ff0000000000000
SIGN = 1 << 63
SINF = 0x7f800000


def round_single(bits):
    sign = (bits & SIGN) >> 32
    mag = bits & (SIGN - 1)
    if not mag:
        return sign, 0
    if mag == INF:
        return sign | SINF, 0
    exponent, m = divmod(mag, ONE)
    if not 1 <= exponent <= 2046:
        return None
    exact = (ONE + m) << (exponent - 1)
    # Exact value is integer units * 2^-1074, smallest normal binary32
    # value is 2^-126. Tiny-before-rounding is outside bounded profile.
    if exact < (1 << 948):
        return None
    exponent = exact.bit_length() - 948
    shift = exact.bit_length() - 24
    denominator = 1 << shift
    q, r = divmod(exact, denominator)
    if 2*r > denominator or (2*r == denominator and q % 2):
        q += 1
    if q == (1 << 24):
        q //= 2
        exponent += 1
    if exponent >= 255:
        return sign | SINF, 0x2800
    return sign | (exponent << 23) | (q - (1 << 23)), (0x0800 if r else 0)


def normal(e, m=0):
    return (e << 52) | m


def vectors():
    rng = random.Random(490291)
    rows = []
    accepted = 0

    def case(a, b, alias=0, mode=0, rb=0, seed=None):
        nonlocal accepted
        r, s = round_single(a), round_single(b)
        ok = int(not mode and not rb and r is not None and s is not None)
        accepted += ok
        if not ok:
            r, s = (0, 0), (0, 0)
        if seed is None:
            seed = 0 if len(rows) % 2 == 0 else rng.getrandbits(30)
        rows.append(" ".join(f"{x:x}" for x in (a, b, r[0], s[0], mode, seed, alias, rb, ok, r[1], s[1])))

    one = normal(1023)
    tie_even = one + (1 << 28)
    tie_odd = one + (3 << 28)
    minnormal = normal(897)
    maxfinite = normal(1150, ((1 << 23)-1) << 29)
    over_tie = maxfinite + (1 << 28)
    assert round_single(SIGN) == (0x80000000, 0)
    assert round_single(INF | SIGN) == (0xff800000, 0)
    assert round_single(one) == (0x3f800000, 0)
    assert round_single(tie_even) == (0x3f800000, 0x800)
    assert round_single(tie_odd) == (0x3f800002, 0x800)
    assert round_single(minnormal) == (0x00800000, 0)
    assert round_single(minnormal-1) is None
    assert round_single(maxfinite) == (0x7f7fffff, 0)
    assert round_single(over_tie-1) == (0x7f7fffff, 0x800)
    assert round_single(over_tie) == (SINF, 0x2800)
    assert round_single(over_tie+1) == (SINF, 0x2800)
    edges = [0, SIGN, INF, INF | SIGN, 1, FRAC, ONE, INF - 1,
             one, one+1, tie_even-1, tie_even, tie_even+1,
             tie_odd-1, tie_odd, tie_odd+1, normal(1023, FRAC),
             minnormal-1, minnormal, minnormal+1, maxfinite-1, maxfinite, maxfinite+1,
             over_tie-1, over_tie, over_tie+1, normal(1151)]
    for a in edges:
        for b in edges:
            for alias in (0, 1):
                case(a, b, alias=alias)
                case(a ^ SIGN, b, alias=alias)
    for e in range(1, 2047):
        a, b = normal(e, rng.getrandbits(52)), normal(e, FRAC)
        case(a, b, alias=e % 2)
        case(a | SIGN, one, alias=e % 2)
    for i in range(16000):
        e, f = rng.randint(1, 2046), rng.randint(1, 2046)
        case(normal(e, rng.getrandbits(52)) | (rng.getrandbits(1)<<63),
             normal(f, rng.getrandbits(52)) | (rng.getrandbits(1)<<63), alias=i % 2)
    for special in (1, FRAC, SIGN | 1, SIGN | FRAC, INF + 1, INF + (1 << 51) + 1, SIGN | INF | 1, minnormal-1):
        for mode in range(16):
            case(special, over_tie, mode=mode)
            case(over_tie, special, mode=mode)
    for mode in range(16):
        for alias in (0, 1):
            case(over_tie, tie_even, alias=alias, mode=mode)
            case(INF, SIGN, alias=alias, mode=mode)
    for rb in range(1,128):
        case(over_tie, one, rb=rb);case(INF, SIGN, alias=1, rb=rb)

    return rows, accepted


def main(path):
    rows, accepted = vectors()
    r = subprocess.run([path], input="\n".join(rows)+"\n", text=True, capture_output=True, timeout=180)
    expected = f"{len(rows)} two-slice FRDS instruction vectors; accepted={accepted} rejected={len(rows)-accepted};"
    if r.returncode or r.stderr or not r.stdout.startswith(expected):
        raise SystemExit(f"FRDS regression exit {r.returncode}: {r.stderr} {r.stdout}")
    print(r.stdout, end="")


if __name__ == "__main__":
    main(sys.argv[1])
