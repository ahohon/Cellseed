"""Independent exact rational screen-plane oracle for ideal geometry reference."""
from fractions import Fraction as F
import struct,hashlib,sys,math,itertools,random
from pathlib import Path
from array import array
W,H=1280,720
vp,si,di,probe_path,fp_src,tex_path=map(Path,sys.argv[1:7]); mode=sys.argv[7]; raw=vp.read_bytes()
sys.path.insert(0,str(fp_src.resolve()))
from fraction_ref import bits,add,product
from divsq_oracle import divsq_oracle
from trans_oracle import lg2_ref,ex2_ref
from tiny_oracle import ex2_tiny_ref,mul_tiny_ref,ieval,rne_tiny
from texture_oracle import sample_ref
tex=tex_path.read_bytes()
assert hashlib.sha256(tex).hexdigest()=="7e3b3a3093c47e257be5d0e5e3f02c0e248f101d6571c8669d7695283b56391a"
import fraction_ref
s=(fp_src/"oracle.py").read_text()
ns=dict(globals());ns.update({k:v for k,v in vars(fraction_ref).items() if not k.startswith("_")})
exec(s[s.index("def exact("):s.index("for name,n,off,lo,hi in")],ns)
expected_fp=ns["expected"]
be=lambda b,o:int.from_bytes(b[o:o+4],'big')
sw=lambda x:(x>>16)|((x&65535)<<16)
lit=[]
for name,h in [('sphere','1716933593de23c305a04d27399ccf42c75f338add56bca91c7428fcf973d8c2'),('donut','692e051ef3b6b3b4ec3737c56e64fa4946134078f51dfc7d9a16ebe239ece015')]:
 code=(fp_src/(name+'-fp.bin')).read_bytes();assert hashlib.sha256(code).hexdigest()==h
 lit.append([[sw(be(code,o+4*k)) for k in range(4)] for o in (0x20,0x40,0xe0,0x120,0x160,0x180,0x1c0,0x1f0,0x210,0x230,0x250)])
records=[tuple(map(int,line.split())) for line in probe_path.read_text().splitlines()]
assert all(len(r)==20 for r in records)
cursor=0;ordinals=[0,0];overwritten=0;sample_pixels=[]
pin={'separate-actual-vertex-model.bin':'d0e401b11af30beb2ee28a89d735af91c0b3e67c21676a2cbe77257e72ef437b','fused-actual-vertex-model.bin':'6337c34d76385e11e7dbdc758583e359a88c2487a99f9ad6b379f36cd37c1a84'}[vp.name]
pins={vp:pin,
 si:'c2ea30cfca8dee0a96b47a25e8524209548326f4c9d17c6e10e9cc8cca105edb',
 di:'86631bfc36bac3f81d98dcb5dda59af59a0596a78b5fbb35838348ef0b6e74c6'}
for p,h in pins.items(): assert hashlib.sha256(p.read_bytes()).hexdigest()==h
def val(x):return F(struct.unpack('>f',struct.pack('>I',x))[0])
def rne(n,d):
 assert d>0
 sign=0 if n>=0 else 0x80000000
 n=abs(n)
 if not n:return 0
 e=n.bit_length()-d.bit_length()
 if (n<d<<e) if e>=0 else (n<<-e<d):e-=1
 assert -126<=e<=127
 if e<=23:n<<=23-e
 else:d<<=e-23
 q,r=divmod(n,d)
 if 2*r>d or (2*r==d and q&1):q+=1
 if q==1<<24:q>>=1;e+=1
 assert 0x800000<=q<0x1000000
 return sign|((e+127)<<23)|(q&0x7fffff)
vertices=[]
for i in range(2147):
 j=i*101;q=struct.unpack_from('>25I',raw,j+1);assert raw[j]==1 and (q[5],q[10],q[15],q[20])==(15,15,7,3)
 x,y,z,w=map(val,q[6:10]);assert w>0 and max(abs(x),abs(y),abs(z))<=w
 a=[val(q[k]) for k in (11,12,13,14,16,17,18,21,22)]
 vertices.append((640+640*x/w,360-360*y/w,F(1,2)+z/(2*w),w,a))
def edge(b,c):
 dx,dy=c[0]-b[0],c[1]-b[1]
 # plane of cross(c-b,p-b), p = (integer x+1/2,y+1/2)
 return (-dy,dx,dy*(b[0]-F(1,2))+dx*(F(1,2)-b[1]))
def norm(a):
 d=math.lcm(*(x.denominator for x in a))
 return tuple(int(x*d) for x in a)+(d,)
def at(a,x,y):return F(a[0]*x+a[1]*y+a[2],a[3])
def combine(e,v):
 return norm(tuple(sum(e[i][j]*v[i] for i in range(3)) for j in range(3)))
tris=[]
owner=array('I',[0xffffffff])*(W*H);depth=array('I',[0xffffff])*(W*H)
bbox=covered=edges=passes=ties=behind=0
for mesh,p in enumerate((si,di)):
 idx=struct.unpack('>6144H',p.read_bytes());off=1058 if mesh else 0
 assert set(idx)==set(range(1089 if mesh else 1058))
 for i in range(0,len(idx),3):
  v=[vertices[off+k] for k in idx[i:i+3]]
  # Independent exact rational screen-edge test.
  a=edge(v[1],v[2]);area=a[0]*(v[0][0]-F(1,2))+a[1]*(v[0][1]-F(1,2))+a[2]
  assert area
  if area<0:v[1],v[2]=v[2],v[1];area=-area
  es=[edge(v[(j+1)%3],v[(j+2)%3]) for j in range(3)]
  top=[(v[(j+2)%3][1]<v[(j+1)%3][1] or (v[(j+2)%3][1]==v[(j+1)%3][1] and v[(j+2)%3][0]>v[(j+1)%3][0])) for j in range(3)]
  ei=[norm(e) for e in es]
  la=[tuple(x/area for x in e) for e in es]
  za=combine(la,[p[2]*0xffffff for p in v])
  inv=combine(la,[1/p[3] for p in v])
  ip=[combine(la,[p[4][k]/p[3] for p in v]) for k in range(9)]
  tid=len(tris);tris.append((ei,top,inv,ip))
  xmin=max(0,math.ceil(min(p[0] for p in v)-F(1,2)));xmax=min(W-1,math.floor(max(p[0] for p in v)-F(1,2)))
  ymin=max(0,math.ceil(min(p[1] for p in v)-F(1,2)));ymax=min(H-1,math.floor(max(p[1] for p in v)-F(1,2)))
  for y in range(ymin,ymax+1):
   for x in range(xmin,xmax+1):
    bbox+=1
    e=[a*x+b*y+c for a,b,c,d in ei]
    if any(v<0 or (v==0 and not tl) for v,tl in zip(e,top)):continue
    covered+=1;edges+=int(0 in e)
    d=round(at(za,x,y));assert 0<=d<=0xffffff
    j=y*W+x
    if d<depth[j]:
     owner[j]=tid;depth[j]=d;passes+=1;ordinals[mesh]+=1
     if (ordinals[mesh]-1)%32==0:
      rec=records[cursor];cursor+=1
      assert rec[:6]==(mesh,ordinals[mesh],i//3,x,y,d),(rec[:6],mesh,ordinals[mesh],i//3,x,y,d)
      w=at(inv,x,y);assert w>0
      a=[at(p,x,y) for p in ip];a=[v if 4<=k<=6 else v/w for k,v in enumerate(a)]
      exp=tuple(rne(v.numerator,v.denominator) for v in a)
      assert rec[6:15]==exp,(rec[6:15],exp)
      obj=(15,list(exp[:4]));normal=(7,list(exp[4:7])+[0]);uv=(3,list(exp[7:9])+[0,0])
      want=expected_fp(obj,normal,uv,lit[mesh],mode,29,True,True)
      assert want[0]=="OK" and want[1]==1 and want[4]==1 and want[5]==40 and want[11]==15 and want[12]==0 and tuple(rec[15:19])==want[14:18] and rec[19]==want[3],(rec,want)
      sample_pixels.append((j,tid))
    elif d==depth[j]:ties+=1
    else:behind+=1
assert cursor==len(records)
assert (len(tris),bbox,covered,passes,ties)==(4096,651352,209634,116954,0)
assert ordinals==[54658,62296]
overwritten=sum(owner[j]!=tid for j,tid in sample_pixels)
assert overwritten>0
print("PASS",mode,"independent ordered screen-plane Fraction geometry",passes,"depth passes;",cursor,"sampled real shader inputs+RGBA+tiny exact;",overwritten,"probes from later-overwritten fragments")
