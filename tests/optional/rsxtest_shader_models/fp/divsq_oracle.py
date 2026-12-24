"""Independent exact Fraction squared comparison for mathematical DIVSQ RN-even."""
from fraction_ref import F,val,bits
import random,subprocess,sys,functools
@functools.lru_cache(maxsize=131072)
def divsq_oracle(a,d):
 if not 0x00800000<=d<=0x7f7fffff:raise ValueError("domain")
 num=val(a)
 if not num:return a
 sq=num*num;den=val(d)
 def cmp(z):return (z*z*den>sq)-(z*z*den<sq)
 if cmp(val(0x00800000))>0:raise ValueError("non-normal")
 low,high=0x00800000,0x7f7fffff
 while low<high:
  mid=(low+high+1)//2
  if cmp(val(mid))<=0:low=mid
  else:high=mid-1
 next_value=F(2)**128 if low==0x7f7fffff else val(low+1)
 midpoint=(val(low)+next_value)/2
 t=cmp(midpoint)
 if t<0 or t==0 and low&1:
  if low==0x7f7fffff:raise ValueError("overflow")
  low+=1
 return (a&0x80000000)|low
if __name__=="__main__":
 exe=sys.argv[1]
 edge=[0,0x80000000,1,0x80000001,0x00800000,0x00800001,0x7f7fffff,0xff7fffff,0x7f800000,0x7fc00000,0x3f800000,0xbf800000,0x40000000,0x40800000,0x41100000,0x3eaaaaab]
 cases=list(__import__('itertools').product(edge,repeat=2))
 rng=random.Random(74109)
 for i in range(4096):
  a=(rng.randrange(2)<<31)|(rng.randrange(1,255)<<23)|rng.randrange(1<<23)
  d=(rng.randrange(1,255)<<23)|rng.randrange(1<<23)
  cases.append((a,d))
 # exact and nonexact edge neighborhoods; exponent sweeps, signs, square denominators
 for e in range(1,255):
  for m in (0,1,0x7fffff):
   for d in (0x3f800000,0x40000000,0x40800000,0x41100000):
    a=e<<23|m;cases.extend(((a,d),(a|0x80000000,d)))
 p=subprocess.run([exe],input=''.join(f"{a:x} {d:x}\n" for a,d in cases),text=True,capture_output=True,check=True)
 lines=p.stdout.splitlines();assert len(lines)==len(cases)
 ok=ref=0
 for line,(a,d) in zip(lines,cases):
  try:z=divsq_oracle(a,d);assert line==f"OK {z:x}",(a,d,line,z);ok+=1
  except ValueError:assert line.startswith("REFUSE "),(a,d,line);ref+=1
 print("DIVSQ independent rational midpoint",len(cases),"cases",ok,"admitted",ref,"refused, all exact model agreement")
