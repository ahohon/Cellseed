"""Independent Decimal enclosure with documented correctly-rounded ln and exp."""
from decimal import Decimal,Context,ROUND_FLOOR,ROUND_CEILING
from fractions import Fraction as F
import functools,struct,random,subprocess,sys
from fraction_ref import val,rne
near=Context(prec=100);down=Context(prec=100,rounding=ROUND_FLOOR);up=Context(prec=100,rounding=ROUND_CEILING)
def bracket(value):return near.next_minus(value),near.next_plus(value)
ln2=bracket(near.ln(Decimal(2)))
def dec(x):return Decimal.from_float(struct.unpack('>f',struct.pack('>I',x))[0])
def same_rne(a,b):
 x,y=rne(F(a)),rne(F(b))
 if x!=y:raise ValueError("oracle interval ambiguous")
 return x
@functools.lru_cache(maxsize=131072)
def lg2_ref(x):
 if x&0x7fffffff==0:return 0xff800000
 if not 0x00800000<=x<0x7f800000:raise ValueError("domain")
 if not (x&0x7fffff):return rne(F(((x>>23)&255)-127))
 a=bracket(near.ln(dec(x)))
 return same_rne(min(down.divide(p,q) for p in a for q in ln2),max(up.divide(p,q) for p in a for q in ln2))
@functools.lru_cache(maxsize=131072)
def ex2_ref(x):
 if x==0xff800000:return 0
 v=val(x)
 floor=v.numerator//v.denominator
 if not -126<=floor<=127:raise ValueError("range")
 if v.denominator==1:return rne(F(2)**floor)
 a=dec(x)
 lo=min(down.multiply(a,p) for p in ln2);hi=max(up.multiply(a,p) for p in ln2)
 return same_rne(bracket(near.exp(lo))[0],bracket(near.exp(hi))[1])
if __name__=="__main__":
 exe=sys.argv[1]
 edge=[0,0x80000000,1,0x80000001,0x00800000,0x00800001,0x7f7fffff,0xff7fffff,0x7f800000,0xff800000,0x7fc00000,0x3f800000,0x3f800001,0x3f7fffff,0xbf800000,0x40000000,0x40800000,0x41100000,0x3eaaaaab,0xc2fc0000,0xc2fc0001,0xc2fbffff,0x42ffffff,0x43000000]
 cases=[(mode,x) for mode in (0,1) for x in edge]
 rng=random.Random(74109)
 for e in range(1,255):
  for m in (0,1,0x7fffff,0x400000):
   cases.append((0,(e<<23)|m))
 for _ in range(4096):
  cases.append((0,rng.randrange(1,255)<<23|rng.randrange(1<<23)))
  # exponents near actual useful range & near zero
  cases.append((1,(rng.randrange(2)<<31)|(rng.randrange(90,135)<<23)|rng.randrange(1<<23)))
 for n in range(-126,128):
  x=struct.unpack('>I',struct.pack('>f',n))[0];cases.append((1,x))
  if n:cases.extend(((1,x-1),(1,x+1)))
 p=subprocess.run([exe],input=''.join(f"{mode} {x:x}\n" for mode,x in cases),text=True,capture_output=True,check=True)
 lines=p.stdout.splitlines();assert len(lines)==len(cases)
 stats={}
 for line,(mode,x) in zip(lines,cases):
  try:z=(lg2_ref if mode==0 else ex2_ref)(x)
  except ValueError:assert line.startswith("REFUSE "),(mode,x,line);kind="domain/refused"
  else:
   if line.startswith("REFUSE "):
    assert "interval ambiguous" in line,(mode,x,line,hex(z));kind="conservative interval refusal"
   else:assert line==f"OK {z:x}",(mode,x,line,hex(z));kind="exact RN model"
  stats[(mode,kind)]=stats.get((mode,kind),0)+1
 print("LG2/EX2 Decimal independent enclosures",len(cases),stats)
