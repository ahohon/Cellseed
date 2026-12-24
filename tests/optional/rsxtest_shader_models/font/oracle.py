"""Independent exact Fraction reference for the 4 real open RSX font quads."""
import struct,hashlib,sys,math,re
from pathlib import Path
from fractions import Fraction as F
wd,before,out=map(Path,sys.argv[1:4])
pins={'position':'8e22ccfae51bbd15c980abede774c934db2ff4d5a9d742bb872b8ceee875ecdc','uv':'cdb9c569b0d76be2949438548c096859e3ad2e5729232d615bbea3fe0bf4cca0','color':'0e35a7a9ddfed7023ceb2df2dd704bdab0808c5645632f63abe4986fe5e16980','texture':'78dab15217034321e1d0439e46e17d1a8b2c512a43999d5590eff20cd01b4347','fragment':'a4f447bd421aa70d1a0e210249d155579234cc5445fa2db6799fa06c4edb9858'}
def read(name):b=(wd/('font-'+name+'-guest.bin')).read_bytes();assert hashlib.sha256(b).hexdigest()==pins[name];return b
def val(word):return F(struct.unpack('>f',struct.pack('>I',word))[0])
def rne(x):
 if not x:return 0
 assert x>0
 n,d=x.numerator,x.denominator
 e=n.bit_length()-d.bit_length()
 if ((n<d<<e) if e>=0 else (n<<-e<d)):e-=1
 assert -126<=e<=127
 if e<=23:n<<=23-e
 else:d<<=e-23
 q=round(F(n,d))
 if q==1<<24:q>>=1;e+=1
 return ((e+127)<<23)|(q&0x7fffff)
p,uv,c,tex,fp=[read(n) for n in ('position','uv','color','texture','fragment')]
probes=[tuple(map(int,l.split())) for l in Path(str(out)+'.probe.txt').read_text().splitlines()]
rgb=bytearray(before.read_bytes());assert len(rgb)==1280*720*3
k=fg=transparent=changed=0
for q in range(4):
 i=q*4;pos=[tuple(map(val,struct.unpack_from('>3I',p,(i+j)*12))) for j in range(4)];coords=[tuple(map(val,struct.unpack_from('>2I',uv,(i+j)*8))) for j in range(4)]
 colors=[struct.unpack_from('>4I',c,(i+j)*16) for j in range(4)]
 screen=[(640+640*x,360-360*y) for x,y,z in pos]
 x0,y0=screen[0];x1,y1=screen[2];s0,t0=coords[0];s1,t1=coords[2]
 assert screen==[(x0,y0),(x1,y0),(x1,y1),(x0,y1)] and coords==[(s0,t0),(s1,t0),(s1,t1),(s0,t1)]
 rx=128*(s1-s0)/(x1-x0);ry=128*(t1-t0)/(y1-y0);assert rx*rx<=2 and ry*ry<=2
 print('quad',q,'rho approx',float(max(rx,ry)))
 assert all(z==0 for x,y,z in pos) and all(t==colors[0] for t in colors)
 for y in range(math.ceil(y0-F(1,2)),math.ceil(y1-F(1,2))):
  for x in range(math.ceil(x0-F(1,2)),math.ceil(x1-F(1,2))):
   s=rne(s0+(F(x)+F(1,2)-x0)*(s1-s0)/(x1-x0));t=rne(t0+(F(y)+F(1,2)-y0)*(t1-t0)/(y1-y0))
   sx=128*val(s)-F(1,2);sy=128*val(t)-F(1,2)
   # Independent tent-kernel convolution rather than four-product interpolation.
   ix=math.floor(sx);iy=math.floor(sy)
   texel=sum(F(tex[(j%128)*128+(i%128)],255)*max(F(0),1-abs(sx-i))*max(F(0),1-abs(sy-j)) for i in range(ix-1,ix+3) for j in range(iy-1,iy+3))
   alpha=rne(texel);cond=val(alpha)>F(1,2)
   rgba=colors[0] if cond else (0,0,0,0)
   if cond:fg+=1
   else:transparent+=1
   off=(y*1280+x)*3;dst=rgb[off:off+3]
   # Binary source alpha, exact RGB blend formula.
   a=val(rgba[3]);out_rgb=bytes(round(255*val(src)*a+old*(1-a)) for src,old in zip(rgba[:3],dst))
   if out_rgb!=dst:changed+=1
   rgb[off:off+3]=out_rgb
   expected=(q,x,y,s,t,alpha,15,*rgba,int(cond),*out_rgb)
   assert probes[k]==expected,(k,probes[k],expected)
   k+=1
assert len(probes)==k==288 and (fg,transparent,changed)==(87,201,87)
assert bytes(rgb)==Path(str(out)+'.rgb.bin').read_bytes()
print('PASS independent Fraction oracle all',k,'font fragments; UV RNE, B8 linear repeated tent, predicate, all four R0 words/mask, exact source-over binary alpha, all RGB surface bytes',len(rgb))
print('foreground',fg,'transparent',transparent,'changed',changed,'SHA',hashlib.sha256(rgb).hexdigest())
