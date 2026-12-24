import sys,struct,math,random,subprocess
cases=[]
for sign in (0,1):
 for exp in range(256):
  for m in (0,1,2,0x3fffff,0x400000,0x400001,0x7ffffe,0x7fffff):cases.append((sign<<31)|(exp<<23)|m)
rng=random.Random(74109);cases += [rng.getrandbits(32) for i in range(4096)]
p=subprocess.run([sys.argv[1]],input=''.join(f'{x:x}\n' for x in cases),text=True,capture_output=True,check=True)
rows=p.stdout.splitlines();assert len(rows)==len(cases)
stats=[0]*4
for x,line in zip(cases,rows):
 v=struct.unpack('>f',struct.pack('>I',x))[0];cc=3 if math.isnan(v) else 0 if v<0 else 1 if v==0 else 2
 assert line==f'{cc} {int(cc in (0,1))}',(x,line,cc);stats[cc]+=1
print("CC classification/LE exact",len(cases),"LT/EQ/GT/UN",stats)
