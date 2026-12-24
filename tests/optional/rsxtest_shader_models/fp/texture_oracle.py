"""Independent exact rational ideal normalized ARGB8 LINEAR sampler."""
from fractions import Fraction as F
import sys,struct,hashlib,random,subprocess,itertools,math
from pathlib import Path
def val(x):
 v=struct.unpack('>f',struct.pack('>I',x))[0]
 if not math.isfinite(v):raise ValueError("nonfinite")
 return F(v)
def bits(x):return struct.unpack('>I',struct.pack('>f',x))[0]
def rne_positive(v):
 if not v:return 0
 e=v.numerator.bit_length()-v.denominator.bit_length()
 if v<F(2)**e:e-=1
 t=v*F(2)**(23-e);q,r=divmod(t.numerator,t.denominator)
 if 2*r>t.denominator or 2*r==t.denominator and q&1:q+=1
 if q==1<<24:q>>=1;e+=1
 assert -126<=e<=0
 return (e+127)<<23|(q&0x7fffff)
def sample_ref(tex,u,v):
 assert len(tex)==65536
 def coords(x):
  x=min(F(255,256),max(F(1,256),val(x)))*128-F(1,2)
  i=x.numerator//x.denominator;return i,min(127,i+1),x-i
 a,b,fx=coords(u);c,d,fy=coords(v)
 weights=((1-fx)*(1-fy),fx*(1-fy),(1-fx)*fy,fx*fy)
 at=((c*128+a)*4,(c*128+b)*4,(d*128+a)*4,(d*128+b)*4)
 out=[]
 for chan in (1,2,3,0):
  z=sum(w*tex[i+chan] for i,w in zip(at,weights))/255
  out.append(rne_positive(z))
 return tuple(out)
if __name__=="__main__":
 tex=Path(sys.argv[1]).read_bytes();v=Path(sys.argv[2]).read_bytes();fifo=Path(sys.argv[3]).read_bytes();exe=sys.argv[4]
 assert hashlib.sha256(tex).hexdigest()=="7e3b3a3093c47e257be5d0e5e3f02c0e248f101d6571c8669d7695283b56391a"
 assert hashlib.sha256(v).hexdigest()=="d0e401b11af30beb2ee28a89d735af91c0b3e67c21676a2cbe77257e72ef437b"
 assert hashlib.sha256(fifo).hexdigest()=="af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693"
 w=struct.unpack('>815I',fifo);i=0;packets={}
 while i<len(w):
  h=w[i];size=(h>>18)&2047;assert size and i+size<len(w);packets[0x1030+4*i]=(h&0x1ffc,w[i+1:i+size+1]);i+=size+1
 want={0x1200:(0x1a00,(0xee62c00,0x1a529)),0x120c:(0x1a10,(0xaae4,)),0x1214:(0x1a18,(0x800080,)),0x121c:(0x1840,(0x100200,)),0x1224:(0x1a0c,(0x80060000,)),0x122c:(0x1a14,(0x02022000,)),0x1234:(0x1a08,(0x10030303,))}
 assert all(packets[k]==v for k,v in want.items())
 # Unit-zero descriptor remains intact across both scene draws, first change is debug font.
 assert all(m not in (0x1a00,0x1a04,0x1a08,0x1a0c,0x1a10,0x1a14,0x1a18,0x1840) for at,(m,_) in packets.items() if 0x1234<at<0x1c28)
 cases=[]
 for i in range(2147):
  at=i*101;assert v[at]==1;words=struct.unpack_from('>25I',v,at+1);assert words[20]==3
  cases.append(("actual endpoint",words[21],words[22]))
 # all exact texel centers independent of actual mesh
 for y in range(128):
  for x in range(128):cases.append(("centers",bits((x+0.5)/128),bits((y+0.5)/128)))
 edge=[0,0x80000000,1,0x80000001,0x3b7fffff,0x3b800000,0x3b800001,0x3f7effff,0x3f7f0000,0x3f7f0001,0x3f800000,0x3f800001,0xbf800000,0x7f7fffff,0xff7fffff,0x7f800000,0xff800000,0x7fc00000,0x3f000000]
 cases += [("edge",x,y) for x,y in itertools.product(edge,repeat=2)]
 rng=random.Random(74109)
 for _ in range(2048):
  cases.append(("synthetic",bits(rng.randrange(-1000,2001)/1000),bits(rng.randrange(-1000,2001)/1000)))
 p=subprocess.run([exe,sys.argv[1]],input=''.join(f"{u:x} {v:x}\n" for _,u,v in cases),text=True,capture_output=True,check=True)
 lines=p.stdout.splitlines();assert len(lines)==len(cases)
 stats={};out=bytearray()
 for (group,u,v),line in zip(cases,lines):
  try:z=sample_ref(tex,u,v)
  except ValueError:assert line.startswith("REFUSE "),(group,u,v,line);kind="REFUSE"
  else:
   got=line.split();assert got[:2]==["OK","1"] and tuple(int(x,16) for x in got[2:])==z,(group,u,v,line,z);kind="OK"
   if group=="actual endpoint":out+=struct.pack('>4I',*z)
  stats[(group,kind)]=stats.get((group,kind),0)+1
 Path("actual-endpoint-rgba-model.bin").write_bytes(out)
 print("Ideal LINEAR clamp-edge exact Fraction oracle",len(cases),"samples",stats)
 print("Actual endpoint model RGBA words",len(out)//4,"SHA",hashlib.sha256(out).hexdigest(),"not fragments/pixels")
 # Exact backing footprint negative check.
 Path("short.bin").write_bytes(tex[:-1]);p=subprocess.run([exe,"short.bin"],input="0 0\n",text=True,capture_output=True,check=True)
 assert p.stdout.startswith("REFUSE ");print("Short backing refused")
