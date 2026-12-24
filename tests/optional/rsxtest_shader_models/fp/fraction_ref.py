import struct,itertools
from fractions import Fraction as F
def bits(x):return struct.unpack('>I',struct.pack('>f',x))[0]
def val(b):
 mag=b&0x7fffffff
 if not mag:return F(0)
 if not 0x00800000<=mag<0x7f800000:raise ValueError("input domain")
 return F(struct.unpack('>f',struct.pack('>I',b))[0])
def decode(b):return val(b),bool(b>>31)
def rne(x,negative_zero=False):
 if not x:return 0x80000000 if negative_zero else 0
 sign=x<0
 x=abs(x);n=x.numerator;d=x.denominator
 e=n.bit_length()-d.bit_length()
 if x<F(2)**e:e-=1
 assert F(2)**e<=x<F(2)**(e+1)
 if e < -126 or e > 127:raise ValueError("range")
 y=x*F(2)**(23-e)
 q,r=divmod(y.numerator,y.denominator)
 if 2*r>y.denominator or (2*r==y.denominator and q%2):q+=1
 if q==1<<24:q>>=1;e+=1
 if e>127:raise ValueError("overflow")
 return int(sign)<<31 | ((e+127)<<23) | (q&0x7fffff)
def add(a,b):
 x=val(a)+val(b)
 return rne(x,not x and a==b==0x80000000)
def product(a,b):
 return (val(a)*val(b),bool((a^b)>>31))
def dot(a,b,dph,mode):
 terms=[product(a[j],b[j]) if not(dph and j==3) else decode(b[j]) for j in range(4)]
 if mode=='fused':
  x=sum(t[0] for t in terms);return rne(x,not x and all(t[0]==0 and t[1] for t in terms))
 if mode=='separate':
  raw=[rne(t[0],t[1] and t[0]==0) for t in terms]
  acc=raw[0]
  for z in raw[1:]:acc=add(acc,z)
  return acc
 # strict oracle: each subset and product must be exact; ambiguous signed zero rejected.
 def exact(x):
  b=rne(x)
  if val(b)!=x:raise ValueError("inexact")
  return b
 xx=[t[0] for t in terms]
 for k in range(1,5):
  for xx_subset in itertools.combinations(xx,k):exact(sum(xx_subset))
 total=sum(xx)
 if not total and (any(xx) or any(t[1] and not t[0] for t in terms)):raise ValueError("zero ambiguity")
 return exact(total)
def read(reg,lane):
 if not reg[0]>>lane&1:raise ValueError("undefined")
 b=reg[1][lane];val(b);return b
