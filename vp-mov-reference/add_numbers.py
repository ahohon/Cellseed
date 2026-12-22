"""Exact rational oracle vs CPU executing the frozen sum.vcg upload, not a local ADD helper."""
from fractions import Fraction
import random, struct, subprocess, sys
from pathlib import Path
def floatof(x):return struct.unpack(">f",struct.pack(">I",x))[0]
def bits(x):return struct.unpack(">I",struct.pack(">f",x))[0]
def predict(a,b):
    def normal(x):return 0<(x>>23 & 255)<255 or (x & 0x7fffffff)==0
    if not normal(a) or not normal(b):return "reject"
    exact=Fraction(floatof(a))+Fraction(floatof(b))
    if not exact:return format((a&b)&0x80000000 if a&0x7fffffff==0 and b&0x7fffffff==0 else 0,"x")
    try:
        # Even if the intermediate double drops bits, the independent Fraction equality below cannot.
        raw=bits(float(exact))
    except OverflowError:return "reject"
    if not normal(raw) or Fraction(floatof(raw))!=exact:return "reject"
    return format(raw,"x")

def main():
    probes=[(0,0),(0,0x80000000),(0x80000000,0x80000000),(0x7f7fffff,0xff7fffff),
            (0x4b800000,0x3f800000),(0x4b800000,0xbf800000),(0x3f800000,0x00800000),
            (0x00800000,0x00800000),(0x80800000,0x80800000),(0x00800001,0x80800000),
            (0x00800000,0x80800000),(0x7f7fffff,0x7f7fffff),(0x7fc00000,0),(1,0),(0x7f800000,0),
            (0x3f800000,0x33800000),(0x3f800000,0xb3800000),(0x00800000,0x80000000)]
    gold=["0","0","80000000","0","reject","4b7fffff","reject","1000000","81000000","reject",
          "0","reject","reject","reject","reject","reject","3f7fffff","800000"]
    if [predict(a,b) for a,b in probes]!=gold:raise AssertionError("independent oracle failed an explicit boundary")
    r=random.Random(920348)
    for _ in range(1500):
        e=r.randrange(1,255); ma=r.getrandbits(23);mb=r.getrandbits(23)
        a=(r.getrandbits(1)<<31)|(e<<23)|ma
        for eb in (e,max(1,e-1),max(1,e-r.choice([23,24,25,53,100])),r.randrange(1,255)):
            b=(r.getrandbits(1)<<31)|(eb<<23)|mb
            probes.append((a,b))
        probes.extend([(a,a^0x80000000),(a,0)])
    tool,cmd=map(lambda x:str(Path(x).resolve()),sys.argv[1:])
    got=subprocess.check_output([tool,"--numbers",cmd],input="".join(f"{a:x} {b:x}\n" for a,b in probes),text=True).splitlines()
    ref=[predict(a,b) for a,b in probes]
    if len(got)!=len(ref):raise ValueError("wrong number of numeric probe decisions")
    for pair,c,want in zip(probes,got,ref):
        if c!=want:raise ValueError(f"{pair}: received {c} instead of {want}")
    print(f"{len(ref)} exact-rational comparisons: {len(ref)-ref.count('reject')} accepted exact results; {ref.count('reject')} explicit rejections")
if __name__=="__main__":main()
