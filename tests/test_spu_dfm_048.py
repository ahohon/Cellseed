#!/usr/bin/env python3
"""Independent exact DFM oracle in 2^-2148 integer units, nearest-even only.

Normal or signed-zero operands; tiny-before-rounding and all special
operands remain explicitly outside this bounded implementation.
"""
import random
import subprocess
import sys

ONE = 1 << 52
FRAC = ONE - 1
INF = 0x7ff0000000000000
SIGN = 1 << 63


def integer_units(bits):
    exponent, m = divmod(bits & (SIGN - 1), ONE)
    if not exponent and not m:
        return 0
    if not 1 <= exponent <= 2046:
        return None
    return (ONE + m) << (exponent - 1)


def multiply(a, b):
    x, y = integer_units(a), integer_units(b)
    if x is None or y is None:
        return None
    sign = (a ^ b) & SIGN
    exact = x * y
    if not exact:
        return sign, 0
    # Unit of exact product: 2^-2148. Binary64 smallest normal: 2^-1022.
    if exact < (1 << 1126):
        return None
    exponent = exact.bit_length() - 1126
    shift = exact.bit_length() - 53
    denominator = 1 << shift
    q, r = divmod(exact, denominator)
    if 2*r > denominator or (2*r == denominator and q % 2):
        q += 1
    if q == (1 << 53):
        q //= 2
        exponent += 1
    if exponent >= 2047:
        return sign | INF, 0x2800
    return sign | (exponent << 52) | (q - ONE), (0x0800 if r else 0)


def normal(e, m=0):
    return (e << 52) | m


def vectors():
    rng = random.Random(4803951)
    rows = []
    accepted = 0

    def case(a, b, c, d, alias=0, mode=0, seed=None):
        nonlocal accepted
        if alias >= 3:
            b, d = a, c
        r, s = multiply(a, b), multiply(c, d)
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
    two = normal(1024)
    smallest = ONE
    largest = INF - 1
    assert multiply(SIGN, one) == (SIGN, 0)
    assert multiply(SIGN, SIGN | one) == (0, 0)
    assert multiply(smallest, one) == (smallest, 0)
    assert multiply(smallest, half) is None
    assert multiply(largest, one) == (largest, 0)
    assert multiply(largest, two) == (INF, 0x2800)
    # Exact halfway cases with even and odd lower candidate.
    assert multiply(onehalf, one + 1) == (onehalf + 2, 0x800)
    assert multiply(onehalf, one + 3) == (onehalf + 4, 0x800)
    # Factor (2^54 - 1)*2^51 = exact halfway at overflow. Adjust both
    # factors to land immediately below and above the threshold.
    a = (2**27 - 1) * 2**26
    b = (2**27 + 1) * 2**25
    below = normal(2046, a - 2 - ONE), normal(1023, b + 1 - ONE)
    tie = normal(2046, a - ONE), normal(1023, b - ONE)
    above = normal(2046, a + 2 - ONE), normal(1023, b - 1 - ONE)
    assert multiply(*below) == (largest, 0x800)
    assert multiply(*tie) == (INF, 0x2800)
    assert multiply(*above) == (INF, 0x2800)
    edge = [
        (0, 0), (SIGN, 0), (SIGN, SIGN), (one, SIGN),
        (one, one), (one, half), (onehalf, one + 1), (onehalf, one + 3),
        (onehalf, one + 2), (largest, one), (largest, one - 1),
        (largest, one + 1), (largest, two), (largest, largest),
        (smallest, one), (smallest, one - 1), (smallest, half),
        (normal(2), half), (normal(2, 1), half),
        (normal(1023, FRAC), normal(1023, FRAC)), below, tie, above,
    ]
    for a, b in edge:
        for i in range(5):
            for signs in (0, SIGN):
                case(a ^ signs, b, b, a ^ signs, alias=i)
                case(a ^ signs, b, one, SIGN, alias=i)
    # All exponent bands with multiplication crossing the normalization boundary.
    for e in range(1, 2047):
        a = normal(e, FRAC)
        b = normal(1023, rng.getrandbits(52))
        case(a, b, normal(e), one, alias=e % 3)
        f = max(1, 1024 - e)
        case(normal(e), normal(f), a, normal(f, FRAC), alias=e % 3)
    for i in range(18000):
        e, f = rng.randint(1, 2046), rng.randint(1, 2046)
        g, h = rng.randint(1, 2046), rng.randint(1, 2046)
        sign = lambda: rng.getrandbits(1) << 63
        case(normal(e, rng.getrandbits(52)) | sign(),
             normal(f, rng.getrandbits(52)) | sign(),
             normal(g, rng.getrandbits(52)) | sign(),
             normal(h, rng.getrandbits(52)) | sign(),
             alias=i % 5)
    # Either source, either lane; other lane would overflow or round.
    specials = (1, FRAC, SIGN | 1, SIGN | FRAC, INF, INF | SIGN, INF + 1, INF + (1 << 51), SIGN | INF | 1)
    for special in specials:
        for mode in range(16):
            for operands in ((special, one, largest, two), (one, special, largest, two),
                             (largest, two, special, one), (largest, two, one, special),
                             (smallest, half, largest, two), (largest, two, smallest, half)):
                case(*operands, mode=mode)
    for mode in range(16):
        for i in range(5):
            case(*tie, onehalf, one + 1, alias=i, mode=mode)
            case(one, SIGN, one, SIGN, alias=i, mode=mode)

    return rows, accepted


def main(path):
    rows, accepted = vectors()
    r = subprocess.run([path], input="\n".join(rows)+"\n", text=True, capture_output=True, timeout=180)
    expected = f"{len(rows)} two-slice DFM instruction vectors; accepted={accepted} rejected={len(rows)-accepted};"
    if r.returncode or r.stderr or not r.stdout.startswith(expected):
        raise SystemExit(f"DFM regression exit {r.returncode}: {r.stderr} {r.stdout}")
    print(r.stdout, end="")


if __name__ == "__main__":
    main(sys.argv[1])
