"""Independent Decimal interval + exact rational IEEE subnormal lattice oracle."""
import struct,random,subprocess,sys,functools
from fractions import Fraction as F
from trans_oracle import dec,ln2,near,up,down,bracket
from fraction_ref import val,rne
def ieval(x):
 m=x&0x7fffffff
 if m>=0x7f800000:raise ValueError("nonfinite")
 return F(struct.unpack('>f',struct.pack('>I',x))[0])
def rne_tiny(x,negative_zero=False):
 if not x:return 0x80000000 if negative_zero else 0
 if abs(x)>=F(2)**-126:return rne(x)
 sign=x<0
 q,r=divmod((abs(x)*2**149).numerator,(abs(x)*2**149).denominator)
 den=(abs(x)*2**149).denominator
 if r*2>den or r*2==den and q&1:q+=1
 return int(sign)<<31|q
@functools.lru_cache(maxsize=131072)
def ex2_tiny_ref(x):
 if x==0xff800000:return 0
 v=val(x)
 if v<=-150:return 0
 floor=v.numerator//v.denominator
 if floor>127:raise ValueError("overflow")
 if v.denominator==1:return rne_tiny(F(2)**floor)
 a=dec(x);lo=min(down.multiply(a,p) for p in ln2);hi=max(up.multiply(a,p) for p in ln2)
 x,y=rne_tiny(F(bracket(near.exp(lo))[0])),rne_tiny(F(bracket(near.exp(hi))[1]))
 if x!=y:raise ValueError("oracle interval ambiguous")
 return x
def mul_tiny_ref(a,b):
 x=ieval(a)*ieval(b)
 return rne_tiny(x,not x and bool((a^b)>>31))
if __name__=="__main__":
 exe=sys.argv[1]
 edge=[0,0x80000000,1,2,0x3fffff,0x7fffff,0x800000,0x800001,0x80000001,0x807fffff,0x80800000,0x7f800000,0xff800000,0x7fc00000,0x7f7fffff,0x3f800000,0x3f000000,0x3f000001,0x3f333333,0x40000000]
 cases=[(1,a,b) for a in edge for b in edge]
 rng=random.Random(74109)
 for _ in range(4096):
  a=(rng.randrange(2)<<31)|rng.randrange(1<<23)
  b=(rng.randrange(2)<<31)|(rng.randrange(1,255)<<23)|rng.randrange(1<<23)
  cases.append((1,a,b))
 for n in range(-175,129):
  x=struct.unpack('>I',struct.pack('>f',n))[0];cases.append((0,x,0))
  if n:cases.extend(((0,x-1,0),(0,x+1,0)))
 for _ in range(4096):
  x=struct.unpack('>I',struct.pack('>f',rng.randrange(-170*65536,-120*65536)/65536))[0];cases.append((0,x,0))
 cases += [(0,x,0) for x in edge]
 p=subprocess.run([exe],input=''.join(f"{m} {a:x}"+(f" {b:x}" if m else "")+'\n' for m,a,b in cases),text=True,capture_output=True,check=True)
 rows=p.stdout.splitlines();assert len(rows)==len(cases)
 stats={}
 for (m,a,b),line in zip(cases,rows):
  try:z=mul_tiny_ref(a,b) if m else ex2_tiny_ref(a)
  except ValueError:assert line.startswith("REFUSE "),(m,a,b,line);kind="domain/refused"
  else:
   if line.startswith("REFUSE "):assert "interval ambiguous" in line,(m,a,b,line,hex(z));kind="conservative refusal"
   else:
    assert line==f"OK {z:x}",(m,a,b,line,hex(z));kind="zero" if not z&0x7fffffff else "subnormal" if z&0x7fffffff<0x800000 else "normal"
  stats[(m,kind)]=stats.get((m,kind),0)+1
 print("IEEE tiny exact independent checks",len(cases),stats)
