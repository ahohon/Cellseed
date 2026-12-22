#!/usr/bin/env python3
"""Independent exact-add oracle in integer units of the smallest binary64 subnormal."""
import random
import subprocess
import sys

FRAC=(1<<52)-1
INF=0x7ff0000000000000
def integer_units(bits):
    if bits==0: return 0
    exponent,m=divmod(bits,1<<52)
    if not 1<=exponent<=2046: return None
    return ((1<<52)+m) << (exponent-1)

def add(a,b):
    x,y=integer_units(a),integer_units(b)
    if x is None or y is None:return None
    exact=x+y
    if not exact:return 0,0
    shift=exact.bit_length()-53
    denominator=1<<shift
    q,r=divmod(exact,denominator)
    if 2*r>denominator or (2*r==denominator and q%2):q+=1
    if q==(1<<53):q//=2;shift+=1
    if shift+1>=2047:return INF,0x2800
    return ((shift+1)<<52)+(q-(1<<52)), (0x0800 if r else 0)

def main(path):
    rng=random.Random(9260411)
    rows=[]
    def case(a,b,c,d,alias=0,mode=0,seed=None):
        if alias>=3:b,d=a,c
        r,s=add(a,b),add(c,d)
        ok=int(not mode and r is not None and s is not None)
        if not ok:r,s=(0,0),(0,0)
        if seed is None:seed=0 if len(rows)%2==0 else rng.getrandbits(30)
        rows.append(" ".join(f"{x:x}" for x in (a,c,b,d,r[0],s[0],mode,seed,alias,ok,r[1],s[1])))
    def normal(e,m=0):return (e<<52)|m
    one=normal(1023);half=normal(1023-53)
    # Independent known ties with even/odd lower candidates; carry into new exponent and overflow.
    assert add(one,half)==(one,0x800) and add(one+1,half)==(one+2,0x800)
    assert add(INF-1,normal(1993))==(INF,0x2800)
    assert add(INF-1,normal(1993)-1)==(INF-1,0x800)
    for a,b in [(0,0),(one,0),(one,one),(one,half-1),(one,half),(one,half+1),(one+1,half),
                (one+FRAC,half),(1<<52,1<<52),(INF-1,1<<52),(INF-1,normal(1993)-1),
                (INF-1,normal(1993)),(INF-1,INF-1)]:
        for i in range(5):case(a,b,b,a,alias=i)
    # Every possible initial exponent displacement, in both operand orders.
    for distance in range(2046):
        a,b=normal(2046,rng.getrandbits(52)),normal(2046-distance,rng.getrandbits(52))
        case(a,b,b,a,alias=distance%3)
    # Every exponent band: same exponent; just below a power boundary; max finite and tiny addend.
    for e in range(1,2047):
        a=normal(e,FRAC);b=normal(e)
        case(a,b,INF-1,b,alias=e%3)
    for i in range(12000):
        e=rng.randint(1,2046);f=max(1,e-rng.choice((0,1,2,51,52,53,54,55,56,60,63,64,65,rng.randrange(e))))
        a=normal(e,rng.getrandbits(52));b=normal(f,rng.getrandbits(52))
        case(a,b,normal(rng.randint(1,2046),rng.getrandbits(52)),normal(rng.randint(1,2046),rng.getrandbits(52)),alias=i%5)
    # Negative zero, signed finite, positive/negative subnormals, infinities, SNaNs/QNaNs;
    # invalid value in EITHER slice/operand; first slice deliberately would have rounded.
    for special in (1,FRAC,1<<63,(1<<63)|one,(1<<63)|1,INF,INF+1,INF+(1<<51),INF|(1<<63)):
        for mode in range(16):
            for operands in ((special,one,one,one),(one,special,one,one),(one,half,special,one),(one,half,one,special)):
                case(*operands,mode=mode)
    for mode in range(16):
        for i in range(5):case(one,half,INF-1,INF-1,alias=i,mode=mode)
    r=subprocess.run([path],input="\n".join(rows)+"\n",text=True,capture_output=True,timeout=120)
    if r.returncode or r.stderr or not r.stdout.startswith(f"{len(rows)} "):
        raise SystemExit(f"DFA regression exit {r.returncode}: {r.stderr} {r.stdout}")
    print(r.stdout,end="")
if __name__=="__main__":main(sys.argv[1])
