#!/usr/bin/env python3
"""Independent exact bigint oracle: directly derive target binade and integer
sqrt quotient rather than binary-search binary32 encodings. Validate both
correct nearest rounding and squared rational relative-error inequalities."""
import math,random,subprocess,sys
SIGN=0x80000000;INF=0x7f800000

def analytical(x):
    assert 0x00800000<=x<INF
    exp=(x>>23)-127;sig=(x&0x7fffff)|0x800000
    # y exponent floor(log2(x^-1/2)); for exact powers of two use the
    # boundary directly, otherwise step below it for even input exponent.
    e=-(exp//2) if exp%2==0 and sig==0x800000 else -((exp+2)//2)
    k=-(exp-23)-2*(e-23)
    assert k>=0
    numerator=1<<k
    q=math.isqrt(numerator//sig)
    assert 1<<23<=q<1<<24
    lhs=(2*q+1)**2*sig;rhs=4*numerator
    if lhs<rhs or (lhs==rhs and q&1):q+=1
    if q==1<<24:q>>=1;e+=1
    y=((e+127)<<23)|(q&0x7fffff)
    # |y/y_exact - 1| <= 2^-24 implies the ISA 2^-12 bound; squared
    # inequalities avoid approximating sqrt and apply to every generated lane.
    power=(exp-23)+2*(e-23)
    lhs=sig*q*q
    if power<0:num,den=lhs,1<<-power
    else:num,den=lhs<<power,1
    for n in (24,12):
        unit=1<<n
        assert (unit-1)**2*den<=num*unit*unit<=(unit+1)**2*den
    return y

def oracle(x,nj,enable,vx):
    mag=x&~SIGN;sign=x&SIGN
    if nj and not mag&0x7f800000:x=sign;mag=0
    if mag>INF:return x|0x00400000,False
    if vx==330:
        if not mag:return sign|INF,False
        if sign:return 0x7fc00000,False
        if mag==INF:return 0,False
        if enable and mag>=0x00800000:return analytical(x),True
    elif vx==266:
        if not mag:return sign|INF,False
        if mag==INF:return sign,False
    return None,False

def rows():
    rng=random.Random(0x1020114a)
    def line(inp,enable,nj,rt=1,rb=2,ra=0,vx=330):
        result=[oracle(x,nj,enable,vx) for x in inp]
        ok=not ra and all(y is not None for y,_ in result)
        taint=ok and any(t for _,t in result)
        out=[y or 0 for y,_ in result]
        return ' '.join(f'{v:x}' for v in (enable,nj,rt,rb,ra,vx,int(ok),int(taint),*inp,*out))+'\n'
    # Every exponent plus low, high, midpoint and varied fraction.
    vals=[e<<23|m for e in range(1,255) for m in (0,1,0x3fffff,0x400000,0x7ffffe,0x7fffff,rng.getrandbits(23))]
    vals += [rng.randrange(0x00800000,INF) for _ in range(52000)]
    for i in range(0,len(vals),4):
        inp=(vals[i:i+4]+[0x41100000]*4)[:4];yield line(inp,1,i%8!=0, i%32,(i//4)%32)
    specials=[0,SIGN,INF,SIGN|INF,INF+1,0xffc12345,0xbf800000,1,SIGN|1,0x7fffff]
    for nj in (0,1):
        for enable in (0,1):
            for i in range(len(specials)):
                yield line([specials[(i+j)%len(specials)] for j in range(4)],enable,nj,i%32,i%32)
                yield line([0x41100000,0x3f800000,0x7f800000,specials[i]],enable,nj,i%32,2)
            for v in vals[:1000:4]:yield line([v]*4,enable,nj)
    for ra in range(1,32):yield line([0x41100000]*4,1,0,1,2,ra)
    for enable in (0,1):yield line([0x41100000]*4,enable,0,1,2,0,266)
    yield line([0x41100000]*4,1,0,2,2)
    assert analytical(0x41100000)==0x3eaaaaab

if __name__=='__main__':subprocess.run([sys.argv[1]],input=''.join(rows()),text=True,check=True)
