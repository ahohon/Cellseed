#!/usr/bin/env python3
"""Exact DFM invalid infinity-times-zero class, preserving 0.48 boundaries."""
import random
import subprocess
import sys
from test_spu_dfm_048 import multiply, normal, INF, SIGN, FRAC

DEFAULT_QNAN = 0x7ff8000000000000
INV = 0x0400


def multiply_invalid(a, b):
    x, y = a & (SIGN - 1), b & (SIGN - 1)
    if (x == INF and y == 0) or (y == INF and x == 0):
        # IBM SPU ISA 1.2 §§9.2,9.2.2: no NaN input, canonical positive
        # default QNaN, only invalid operation, independent of input signs.
        return DEFAULT_QNAN, INV
    return multiply(a, b)


def vectors():
    rng = random.Random(500291)
    rows = []
    accepted = 0

    def case(a, b, c, d, alias=0, mode=0, seed=None):
        nonlocal accepted
        if alias >= 3:
            b, d = a, c
        r, s = multiply_invalid(a, b), multiply_invalid(c, d)
        ok = int(not mode and r is not None and s is not None)
        accepted += ok
        if not ok:
            r, s = (0, 0), (0, 0)
        if seed is None:
            seed = 0 if len(rows) % 2 == 0 else rng.getrandbits(30)
        rows.append(" ".join(f"{x:x}" for x in (a, c, b, d, r[0], s[0], mode, seed, alias, ok, r[1], s[1])))

    one = normal(1023)
    half = normal(1022)
    onehalf = one + (1 << 51)
    largest = INF - 1
    invalid_pairs = [(i, z) for i in (INF, INF | SIGN) for z in (0, SIGN)]
    invalid_pairs += [(z, i) for i, z in invalid_pairs[:]]
    accepted_pairs = [(0, 0), (SIGN, one), (one, SIGN), (one, one), (one, half),
                      (onehalf, one + 1), (largest, largest), (largest | SIGN, largest)]
    rejected_pairs = [(INF, one), (one, INF), (INF, INF), (INF | SIGN, one),
                      (INF + 1, 0), (0, INF + (1 << 51)), (INF + 1, INF),
                      (1, INF), (INF, SIGN | FRAC), (FRAC, one), (normal(1), half)]
    for a, b in invalid_pairs:
        assert multiply_invalid(a,b) == (DEFAULT_QNAN, INV)
        for c, d in invalid_pairs + accepted_pairs + rejected_pairs:
            for alias in range(5):
                case(a,b,c,d,alias=alias)
                case(c,d,a,b,alias=alias)
                # Both lane control fields gated even for invalid class.
                for mode in range(1,16):
                    if alias < 3:
                        case(a,b,c,d,alias=alias,mode=mode)
    for a,b in rejected_pairs:
        assert multiply_invalid(a,b) is None
    for i in range(4096):
        a,b = invalid_pairs[i%len(invalid_pairs)]
        e,f = rng.randint(1,2046),rng.randint(1,2046)
        c,d = normal(e,rng.getrandbits(52)),normal(f,rng.getrandbits(52))
        if i%2:c|=SIGN
        if i%4==0:d|=SIGN
        case(a,b,c,d,alias=i%3)
        case(c,d,a,b,alias=i%3)
    return rows, accepted


def main(path):
    rows, accepted = vectors()
    r = subprocess.run([path], input="\n".join(rows)+"\n", text=True, capture_output=True, timeout=180)
    expected = f"{len(rows)} two-slice DFM instruction vectors; accepted={accepted} rejected={len(rows)-accepted};"
    if r.returncode or r.stderr or not r.stdout.startswith(expected):
        raise SystemExit(f"DFM invalid regression exit {r.returncode}: {r.stderr} {r.stdout}")
    print('DFM invalid class:', r.stdout, end="")


if __name__ == "__main__":
    main(sys.argv[1])
