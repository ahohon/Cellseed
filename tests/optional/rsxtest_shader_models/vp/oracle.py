"""Independent exact rational binary32 RN-even oracle (not PS3 hardware calibration)."""
import struct,hashlib,subprocess,sys,random,itertools
from fractions import Fraction as F
from pathlib import Path
fifo=Path(sys.argv[1]).read_bytes();meshdir=Path(sys.argv[2]);exe=sys.argv[3]
assert hashlib.sha256(fifo).hexdigest()=="af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693"
w=struct.unpack('>815I',fifo);i=0;packets={}
while i<len(w):
 h=w[i];size=(h>>18)&2047;assert size and i+size<len(w);packets[0x1030+4*i]=(h&0x1ffc,w[i+1:i+size+1]);i+=size+1
assert i==815
code=struct.pack('>48I',*(packets[0x1300][1]+packets[0x1384][1]))
assert code==struct.pack('>48I',*(packets[0x1764][1]+packets[0x17e8][1]))
assert hashlib.sha256(code).hexdigest()=="8189b09594995983d40e47f929927d779eec47de91e9c528c948c23110a08659"
Path("actual-vp.bin").write_bytes(code)
def constants(lo,hi):
 result=[None]*9
 for at,(m,words) in packets.items():
  if lo<=at<=hi:
   assert m==0x1efc and len(words)==5;result[words[0]]=(15,list(words[1:]))
 assert all(result);return result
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
def expected(inps,c,mode):
 temp=[None]*4;out={n:[0,[0]*4] for n in (0,7,8,9)}
 for pc in range(12):
  try:
   if pc<4:
    a=[read(inps[0],j) for j in range(3)]+[0];b=[read(c[pc+4],j) for j in range(4)]
    temp[pc]=dot(a,b,True,mode)
   elif pc<8:
    if any(v is None for v in temp):raise ValueError("undefined")
    v=dot([read(c[pc-4],j) for j in range(4)],temp,False,mode)
    out[0][0]|=1<<(pc-4);out[0][1][pc-4]=v
   elif pc==8:out[7][0]|=8;out[7][1][3]=read(c[8],0)
   else:
    target,source,lanes={9:(7,0,3),10:(8,1,3),11:(9,2,2)}[pc]
    for j in range(lanes):
     out[target][0]|=1<<j;out[target][1][j]=read(inps[source],j)
  except ValueError:return ("REFUSE",pc)
 return ("OK",15,*temp,*[x for reg in out.values() for x in [reg[0],*reg[1]]])
cases=[];actual_count=0;meshes=[]
for name,count,lo,hi,digest,idigest in [
 ('sphere',1058,0x13e0,0x14a0,'9e46db39e73bc53ed0ad193dcf01ed1c7cebdbabf002fcead98084bc7de642b8','c2ea30cfca8dee0a96b47a25e8524209548326f4c9d17c6e10e9cc8cca105edb'),
 ('donut',1089,0x1844,0x1904,'81640f4bad285a4308744136275f619ba9e69fb1bf71a6c49b267e261666c893','86631bfc36bac3f81d98dcb5dda59af59a0596a78b5fbb35838348ef0b6e74c6')]:
 v=(meshdir/(name+'-vertices.bin')).read_bytes();idx=(meshdir/(name+'-indices.bin')).read_bytes()
 assert hashlib.sha256(v).hexdigest()==digest and hashlib.sha256(idx).hexdigest()==idigest and len(v)==count*48 and len(idx)==12288
 indices=struct.unpack('>6144H',idx);assert set(indices)==set(range(count));meshes.append((name,count,indices))
 c=constants(lo,hi)
 for at in range(0,len(v),48):
  q=struct.unpack_from('>12I',v,at);cases.append((name,[(7,list(q[:4])),(7,list(q[4:8])),(3,list(q[8:12]))],c))
 actual_count+=count
# Independent numerical discriminators: exponent spread, sign, exact half-way, cancellation, signed zero, range.
rng=random.Random(74109)
def values(xs):return (15,[bits(x) for x in xs])
fixed=[values([0.25,0.5,0.75,1.0]) for _ in range(8)]+[values([1,0,0,0])]
for trial in range(1024):
 x=[rng.randrange(-64,65)/16 for _ in range(3)]+[0]
 c=[(15,[(rng.randrange(2)<<31)|(rng.randrange(1,255)<<23)|rng.randrange(1<<23) for _ in range(4)]) for _ in range(8)]+[values([1,0,0,0])]
 cases.append(("random",[values(x),values([1,2,3,4]),values([1,2,3,4])],c))
for a in (0,0x80000000,1,0x80000001,0x7f800000,0x7fc00000,0x00800000,0x7f7fffff,0x3f800000,0x3f800001):
 for b in (0,0x80000000,0x00800000,0x7f7fffff,0x3f000000,0x3f800000,0x33800000,0xb3800000):
  c=[(15,[b,b,b,b]) for _ in range(8)]+[values([1,0,0,0])]
  cases.append(("edge",[(7,[a,a,a,0]),values([1,2,3,4]),values([1,2,3,4])],c))
# ties, signed cancellations, fused disagreement patterns on real-format DPH/DP4.
for x in (0x3f800000,0x3f800001,0x3f7fffff,0xbf800000,0xbf800001):
 for y in (0x33800000,0xb3800000,0x337fffff,0x33800001):
  c=[values([1,1,1,1]) for _ in range(8)]+[values([1,0,0,0])]
  c[4]=(15,[x,0x3f800000,0x3f800000,y])
  cases.append(("round-edge",[(7,[0x3f800000,0,0,0]),values([1,2,3,4]),values([1,2,3,4])],c))
for idx in range(3):
 inp=[values([1,2,3,4]),values([1,2,3,4]),values([1,2,3,4])];inp[idx]=(14,inp[idx][1]);cases.append(("undefined",inp,fixed))
# actual+synthetic, compare every defined and placeholder word/taint, no partial if refusal.
inp="".join(str(n)+" "+" ".join(f"{word:x}" for reg in regs+const for word in [reg[0],*reg[1]])+"\n" for n,(group,regs,const) in enumerate(cases))
all_results={}
for mode in ('strict','separate','fused'):
 p=subprocess.run([exe,"actual-vp.bin",mode],input=inp,text=True,capture_output=True,check=True)
 lines=p.stdout.splitlines();assert len(lines)==len(cases)
 stats={};results=[]
 for n,(line,(group,regs,const)) in enumerate(zip(lines,cases)):
  got=line.split();assert int(got[0])==n
  want=expected(regs,const,mode)
  if want[0]=="OK":
   assert got[1]=="OK" and int(got[2])==(mode!='strict') and tuple(int(x,16) for x in got[3:])==want[1:],(mode,n,line,want)
   results.append(tuple(int(x,16) for x in got[3:]))
  else:
   assert got[1]=="REFUSE" and int(got[2])==want[1],(mode,n,line,want);results.append(None)
  stats[(group,want[0])]=stats.get((group,want[0]),0)+1
 print(mode,len(cases),"oracle matches",stats)
 all_results[mode]=results
 # Serialize only authentic guest-vertex model results, with explicit mask fields, not a frame.
 if mode!="strict":
  out=bytearray()
  for v in results[:actual_count]:
   if v is None:out+=b'\0'+bytes(25*4)
   else:out+=b'\1'+struct.pack('>25I',*v)
  path=Path(mode+'-actual-vertex-model.bin');path.write_bytes(out)
  print(mode,"actual model result bytes",len(out),hashlib.sha256(out).hexdigest())
off=0
for name,count,indices in meshes:
 sa=all_results["separate"][off:off+count];fu=all_results["fused"][off:off+count]
 same=diff=bad=lanes=0
 for a,b in zip(sa,fu):
  if a is None or b is None:bad+=1
  elif a==b:same+=1
  else:
   diff+=1;lanes+=sum(x!=y for x,y in zip(a,b))
 print(name,"actual vertices",count,"models agree",same,"differ",diff,"refused",bad,"different words",lanes)
 print(name,"first indexed vertex",indices[0],"separate",sa[indices[0]],"fused",fu[indices[0]])
 off+=count
print("No render/PS3 calibration. Explicit mathematical model taint checked for every admitted rounded evaluation.")
