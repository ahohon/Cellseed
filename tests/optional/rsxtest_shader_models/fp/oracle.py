import struct,hashlib,subprocess,sys,random,itertools
from pathlib import Path
from fraction_ref import F,bits,val,rne,add,product
from divsq_oracle import divsq_oracle
fifo=Path(sys.argv[1]).read_bytes();shader=Path(sys.argv[2]).read_bytes();vertexfile=Path(sys.argv[3]).read_bytes();exe=sys.argv[4]
assert hashlib.sha256(fifo).hexdigest()=="af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693"
assert hashlib.sha256(vertexfile).hexdigest()=="d0e401b11af30beb2ee28a89d735af91c0b3e67c21676a2cbe77257e72ef437b"
be=lambda b,o:int.from_bytes(b[o:o+4],'big')
sw=lambda x:(x>>16)|((x&65535)<<16)
fp=shader[be(shader,12):be(shader,12)+be(shader,16)]
assert hashlib.sha256(fp).hexdigest()=="4ccd799656b4afdc8b90f8756245c2e0c066d246a8dc5d58710c9a8da712a8f3"
w=struct.unpack('>815I',fifo);i=0;packets={}
while i<len(w):
 h=w[i];size=(h>>18)&2047;assert size and i+size<len(w);packets[0x1030+4*i]=(h&0x1ffc,(h>>13)&7,w[i+1:i+size+1]);i+=size+1
def patch(lo,hi):
 result=bytearray(fp);addresses=sorted(packets);seen=set()
 for at,(m,sub,data) in packets.items():
  if lo<=at<hi and (m,sub)==(0x400,5):
   j=addresses.index(at);p,sz,sz2=packets[addresses[j-1]][2];dest=packets[addresses[j-3]][2][0]
   n=sz&65535;off=dest+4*(p&65535)-0xee72c80;assert off in (0x20,0x40,0xe0,0x180,0x1c0,0x1f0,0x230) and off not in seen;seen.add(off)
   result[off:off+4*n]=struct.pack('>'+str(n)+'I',*data[:n])
 assert len(seen)==7;return bytes(result)
def exact(x):
 b=rne(x)
 if val(b)!=x:raise ValueError("inexact")
 return b
def addop(a,b,mode):
 if mode!="strict":return add(a,b)
 total=val(a)+val(b);z=exact(total)
 if not total and (a or b):raise ValueError("zero ambiguity")
 return z
def dot3(a,b,mode):
 terms=[product(x,y) for x,y in zip(a,b)]
 if mode=='fused':
  total=sum(t[0] for t in terms);return rne(total,not total and all(t[0]==0 and t[1] for t in terms))
 if mode=='separate':
  raw=[rne(t[0],t[1] and t[0]==0) for t in terms]
  return add(add(raw[0],raw[1]),raw[2])
 nums=[t[0] for t in terms]
 for k in range(1,4):
  for subset in itertools.combinations(nums,k):exact(sum(subset))
 total=sum(nums)
 if not total and (any(nums) or any(t[1] for t in terms)):raise ValueError("zero ambiguity")
 return exact(total)
def expected(inp,normal,lit,mode,count,upstream):
 r=[(0,[0]*4) for _ in range(4)]
 slots=[0,1,3,5,6,7,8,9,10,11,12,13,15,16,17,19]
 for j in range(count):
  try:
   if j==0:
    if inp[0]!=15:raise ValueError("undefined")
    for x in inp[1]:val(x)
    r[1]=(15,list(inp[1]))
   elif j==1:
    r[2]=(7,[addop(lit[0][i],r[1][1][i]^0x80000000,mode) for i in range(3)]+[0])
   elif j==2:
    r[1]=(15,[addop(lit[1][i],r[1][1][i]^0x80000000,mode) for i in range(3)]+[r[1][1][3]])
   elif j==3:
    v=r[2][1][:3];r[2]=(15,v+[dot3(v,v,mode)])
   elif j==4:
    if mode=="strict":raise ValueError("strict DIVSQ")
    v=r[2][1];r[2]=(15,[divsq_oracle(v[k],v[3]) for k in range(3)]+[v[3]])
   elif j==5:
    v=r[1][1][:3];r[1]=(15,v+[dot3(v,v,mode)])
   elif j==6:
    v=r[1][1];r[1]=(15,[divsq_oracle(v[k],v[3]) for k in range(3)]+[v[3]])
   elif j==7:
    r[1]=(15,[addop(r[2][1][k],r[1][1][k],mode) for k in range(3)]+[r[1][1][3]])
   elif j==8:
    if normal[0]&7!=7:raise ValueError("undefined normal")
    v=normal[1][:3];r[3]=(1,[dot3(v,v,mode),0,0,0])
   elif j==9:
    v=r[1][1][:3];r[1]=(15,v+[dot3(v,v,mode)])
   elif j==10:
    v=r[1][1];r[1]=(15,[divsq_oracle(v[k],v[3]) for k in range(3)]+[v[3]])
   elif j==11:
    for x in lit[2]:val(x)
    r[0]=(15,list(lit[2]))
   elif j==12:
    if normal[0]&7!=7:raise ValueError("undefined normal")
    r[3]=(7,[divsq_oracle(x,r[3][1][0]) for x in normal[1][:3]]+[0])
   elif j==13:
    v=r[1][1];r[1]=(15,[dot3(v[:3],r[3][1][:3],mode),*v[1:]])
   elif j==14:
    a=r[1][1][0];b=lit[3][0]
    if not val(a) and not val(b):z=a&b
    else:z=a if val(a)>=val(b) else b
    r[1][1][0]=z
   elif j==15:
    v=r[2][1];r[2]=(15,[dot3(r[3][1][:3],v[:3],mode),*v[1:]])
  except ValueError:return ("REFUSE",slots[j])
 return ("OK",int(upstream or mode!="strict"),slots[count] if count<16 else 20,*[x for mask,reg in r for x in [mask,*reg]])
for name,n,off,lo,hi in [('sphere',1058,0,0x14b8,0x1670),('donut',1089,1058,0x191c,0x1ad4)]:
 code=patch(lo,hi);Path(name+'-fp.bin').write_bytes(code)
 lit=[[sw(be(code,j+4*k)) for k in range(4)] for j in (0x20,0x40,0xe0,0x120)]
 endpoints=[]
 for j in range(n):
  at=(off+j)*101;assert vertexfile[at]==1
  values=struct.unpack_from('>25I',vertexfile,at+1)
  # R0 temp [0..4], o0 [5..9], o7 position [10..14].
  assert values[10]==15
  endpoints.append(((values[10],list(values[11:15])),(values[15],list(values[16:20]))))
 # Add synthetic controls with no claims of real fragments.
 for v in (0x7f800000,0x7fc00000,1,0x80000000,0x7f7fffff,0x00800000):
  endpoints.append(((15,[v,0,0,0x3f800000]),(7,[v,0,0,0])))
 endpoints.append(((7,[0,0,0,0]),(7,[0,0,0,0])))
 endpoints.append(((15,[0,0,0,0x3f800000]),(3,[0,0,0,0])))
 rng=random.Random(74109)
 for _ in range(128):endpoints.append(((15,[bits(rng.randrange(-400,401)/16) for i in range(3)]+[0x3f800000]),(7,[bits(rng.randrange(-64,65)/16) for i in range(3)]+[0])))
 inp="".join(str(j)+" "+" ".join(f"{x:x}" for x in [int(j<n),reg[0][0],*reg[0][1],reg[1][0],*reg[1][1]])+"\n" for j,reg in enumerate(endpoints))
 for mode in ('strict','separate','fused'):
  for count in range(1,17):
   p=subprocess.run([exe,name+'-fp.bin',mode,str(count)],input=inp,text=True,capture_output=True,check=True)
   rows=p.stdout.splitlines();assert len(rows)==len(endpoints)
   accepted=0
   for j,(row,reg) in enumerate(zip(rows,endpoints)):
    got=row.split();assert int(got[0])==j
    want=expected(reg[0],reg[1],lit,mode,count,j<n)
    if want[0]=="OK":
     assert got[1]=='OK' and (int(got[2]),int(got[3]),*(int(x,16) for x in got[4:]))==want[1:],(name,mode,count,j,row,want)
     accepted+=j<n
    else:assert got[1]=='REFUSE' and int(got[2])==want[1],(name,mode,count,j,row,want)
   print(name,mode,"prefix",count,"oracle matches",len(endpoints),"actual endpoint accepts",accepted,"of",n,"next slot",([1,3,5,6,7,8,9,10,11,12,13,15,16,17,19,20][count-1]))
print("Endpoint varyings only, NOT raster fragments or pixels. DIVSQ explicit mathematical RN model; next slot20 LG2 remains unexecuted. IN5 uses actual vertex endpoint normal, not raster interpolation.")

# Explicit unsupported modifiers/control and literal/next-op boundary mutations.
b=Path("sphere-fp.bin").read_bytes();negative=0
for slot in (0,1,3,5):
 for word,bit in ((0,31),(0,7),(0,8),(0,17),(0,0),(1,29),(1,18),(2,31),(2,28),(3,31)):
  q=bytearray(b);at=slot*16+word*4;v=sw(be(q,at))^(1<<bit);q[at:at+4]=sw(v).to_bytes(4,"big")
  Path("bad.bin").write_bytes(q)
  p=subprocess.run([exe,"bad.bin","strict","4"],input="",text=True,capture_output=True)
  assert p.returncode==1 and p.stdout.startswith("DECODE REFUSE"),(slot,word,bit,p.stdout)
  negative+=1
for q in (b[:-1],b+b'\0'*16,b[:320]+bytes(16)+b[336:]):
 Path("bad.bin").write_bytes(q)
 p=subprocess.run([exe,"bad.bin","strict","4"],input="",text=True,capture_output=True)
 assert p.returncode==1 and p.stdout.startswith("DECODE REFUSE");negative+=1
for slot in (6,8,12,15):
 q=bytearray(b);at=slot*16+8;v=sw(be(q,at))^(1<<11);q[at:at+4]=sw(v).to_bytes(4,"big")
 Path("bad.bin").write_bytes(q)
 p=subprocess.run([exe,"bad.bin","strict","4"],input="",text=True,capture_output=True)
 assert p.returncode==1 and p.stdout.startswith("DECODE REFUSE");negative+=1
for slot in (10,15):
 q=bytearray(b);at=slot*16+12;v=sw(be(q,at))^(1<<31);q[at:at+4]=sw(v).to_bytes(4,"big")
 Path("bad.bin").write_bytes(q)
 p=subprocess.run([exe,"bad.bin","strict","4"],input="",text=True,capture_output=True)
 assert p.returncode==1 and p.stdout.startswith("DECODE REFUSE");negative+=1
print("Unsupported decode guards",negative,"PASS")
