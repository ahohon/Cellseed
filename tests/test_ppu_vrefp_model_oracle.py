#!/usr/bin/env python3
"""Independent exact bigint oracle for positive-normal reciprocal estimates.
Direct integer division in derived binade, no binary search or host FP."""
import random,subprocess,sys
SIGN=0x80000000;INF=0x7f800000

def analytical(x):
    assert 0x00800000<=x<=0x7e800000
    exp=(x>>23)-127;sig=(x&0x7fffff)|0x800000
    e=-exp if sig==0x800000 else -exp-1
    k=-(exp-23)-(e-23)
    numerator=1<<k
    q,rem=divmod(numerator,sig)
    assert 1<<23<=q<1<<24
    if 2*rem>sig or (2*rem==sig and q&1):q+=1
    if q==1<<24:q>>=1;e+=1
    y=((e+127)<<23)|(q&0x7fffff)
    power=(exp-23)+(e-23);product=sig*q
    if power<0:num,den=product,1<<-power
    else:num,den=product<<power,1
    # |x*y-1| is exactly relative error of y versus 1/x.
    for bits in (24,12):assert abs(num-den)*(1<<bits)<=den
    return y

def oracle(x,nj,enable,vx):
    mag=x&~SIGN;sign=x&SIGN
    if nj and not mag&0x7f800000:x=sign;mag=0
    if mag>INF:return x|0x00400000,False
    if vx==266:
        if not mag:return sign|INF,False
        if mag==INF:return sign,False
        if enable and 0x00800000<=x<=0x7e800000:return analytical(x),True
    elif vx==330:
        if not mag:return sign|INF,False
        if sign:return 0x7fc00000,False
        if mag==INF:return 0,False
    return None,False

def rows():
    rng=random.Random(0x1000110a)
    def line(inp,enable,nj,rt=1,rb=2,ra=0,vx=266):
        result=[oracle(x,nj,enable,vx) for x in inp]
        ok=not ra and all(y is not None for y,_ in result);taint=ok and any(t for _,t in result);out=[y or 0 for y,_ in result]
        return ' '.join(f'{v:x}' for v in (enable,nj,rt,rb,ra,vx,int(ok),int(taint),*inp,*out))+'\n'
    vals=[e<<23|m for e in range(1,253) for m in (0,1,0x3fffff,0x400000,0x7ffffe,0x7fffff,rng.getrandbits(23))]+[0x7e800000]
    vals += [rng.randrange(0x00800000,0x7e800001) for _ in range(52000)]
    for i in range(0,len(vals),4):
        inp=(vals[i:i+4]+[0x3f800000]*4)[:4];yield line(inp,1,i%8!=0,i%32,(i//4)%32)
    specials=[0,SIGN,INF,SIGN|INF,INF+1,0xffc12345,0xbf800000,1,SIGN|1,0x7fffff,0x7e800001,0x7f7fffff]
    for nj in (0,1):
        for enable in (0,1):
            for i in range(len(specials)):
                yield line([specials[(i+j)%len(specials)] for j in range(4)],enable,nj,i%32,i%32)
                yield line([0x3f800000,0x41100000,0x7f800000,specials[i]],enable,nj,i%32,2)
            for v in vals[:1000:4]:yield line([v]*4,enable,nj)
    for ra in range(1,32):yield line([0x3f800000]*4,1,0,1,2,ra)
    for enable in (0,1):yield line([0x41100000]*4,enable,0,1,2,0,330)
    yield line([0x3f800000]*4,1,0,2,2)
    assert analytical(0x3f800000)==0x3f800000

if __name__=='__main__':subprocess.run([sys.argv[1]],input=''.join(rows()),text=True,check=True)
