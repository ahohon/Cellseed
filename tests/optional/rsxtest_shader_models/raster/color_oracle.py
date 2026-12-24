"""Audit all quantized RGB bytes and independently evaluate a deterministic subset of real ideal winners."""
import hashlib,sys,struct,itertools,random
from pathlib import Path
src,tex_path,pre,out=map(Path,sys.argv[1:5]);mode=sys.argv[5]
sys.path.insert(0,str(src.resolve()))
from fraction_ref import F,bits,val,rne,add,product
from divsq_oracle import divsq_oracle
from trans_oracle import lg2_ref,ex2_ref
from tiny_oracle import ex2_tiny_ref,mul_tiny_ref,ieval,rne_tiny
from texture_oracle import sample_ref
tex=tex_path.read_bytes()
assert hashlib.sha256(tex).hexdigest()=="7e3b3a3093c47e257be5d0e5e3f02c0e248f101d6571c8669d7695283b56391a"
s=(src/"oracle.py").read_text();exec(s[s.index("def exact("):s.index("for name,n,off,lo,hi in")])
be=lambda b,o:int.from_bytes(b[o:o+4],'big')
sw=lambda x:(x>>16)|((x&65535)<<16)
lit=[]
for name,h in [('sphere','1716933593de23c305a04d27399ccf42c75f338add56bca91c7428fcf973d8c2'),('donut','692e051ef3b6b3b4ec3737c56e64fa4946134078f51dfc7d9a16ebe239ece015')]:
 code=(src/(name+'-fp.bin')).read_bytes();assert hashlib.sha256(code).hexdigest()==h
 lit.append([[sw(be(code,o+4*k)) for k in range(4)] for o in (0x20,0x40,0xe0,0x120,0x160,0x180,0x1c0,0x1f0,0x210,0x230,0x250)])
r=Path(str(pre)+'.inputs.bin').read_bytes();c=Path(str(out)+'.rgba-words.bin').read_bytes()
owner=Path(str(pre)+'.owner.bin').read_bytes()
rgb=Path(str(out)+'.rgb.bin').read_bytes();mask=Path(str(out)+'.mask.bin').read_bytes()
n=len(r)//48;assert len(c)==n*25 and len(rgb)==1280*720*3 and len(mask)==1280*720
assert all(m in (0,1) for m in mask) and sum(mask)==n
idx={};q=0
for j in range(len(mask)):
 if not mask[j]:
  assert be(owner,j*4)==0xffffffff and rgb[j*3:j*3+3]==b'\0\0\0'
  continue
 record=struct.unpack_from('>12I',r,q*48)
 pid,tri,valid,*rgba=struct.unpack_from('>IIB4I',c,q*25)
 assert pid==j==record[0] and tri==record[1]==be(owner,j*4) and valid==1 and rgba[-1]==0x3f800000
 quant=bytes(round(max(F(0),min(F(1),ieval(x)))*255) for x in rgba[:3])
 assert quant==rgb[j*3:j*3+3]
 idx.setdefault(tri,q)
 q+=1
assert q==n
sample=set(idx.values());sample.update(random.Random(69177).sample(range(n),4096));sample.update((0,n-1))
if len(sys.argv)>6 and sys.argv[6]=='all':sample=set(range(n))
for k in sorted(sample):
 rec=struct.unpack_from('>12I',r,k*48);pid,tri,valid,*rgba=struct.unpack_from('>IIB4I',c,k*25)
 assert pid==rec[0] and tri==rec[1] and valid
 obj=(15,list(rec[3:7]));normal=(7,list(rec[7:10])+[0]);uv=(3,list(rec[10:12])+[0,0])
 want=expected(obj,normal,uv,lit[tri>=2048],mode,29,True,True)
 assert want[0]=='OK' and want[1]==1 and want[4]==1 and want[5]==40 and want[11]==15 and want[12]==0 and tuple(rgba)==want[14:18],(k,rec,want,rgba)
print("All",len(mask),"pixel masks and",len(rgb),"quantized RGB bytes independently checked, including all cleared pixels.")
print("Independent full29-op Fraction/Decimal + ideal texture model compared",len(sample),"actual ideal winner samples (one per visible triangle plus deterministic random),",len(idx),"triangles represented, RGBA exact.")
