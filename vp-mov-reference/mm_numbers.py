"""Float ordering oracle for two frozen compiled programs; Python doubles exactly represent all binary32 inputs."""
from pathlib import Path
import itertools, random, struct, subprocess, sys
def predict(a,b):
    def allowed(v):return (v&0x7fffffff)==0 or 0<((v>>23)&255)<255
    if not allowed(a) or not allowed(b) or {a,b}=={0,0x80000000}:return "reject reject"
    value=lambda v:struct.unpack(">f",struct.pack(">I",v))[0]
    x,y=value(a),value(b)
    if x==y and a!=b:raise AssertionError("ambiguous numeric tie")
    return f"{(a if x<=y else b):x} {(a if x>=y else b):x}"
def main():
    S=0x80000000
    edges=(0,1,0x007fffff,0x00800000,0x00800001,0x3f7fffff,0x3f800000,
           0x3f800001,0x7f7ffffe,0x7f7fffff,0x7f800000,0x7fc00001,0x7f800011)
    values=list(edges)+[n|S for n in edges]
    pairs=list(itertools.product(values,repeat=2))
    r=random.Random(2222038)
    for _ in range(1600):
        a,b=r.getrandbits(32),r.getrandbits(32)
        pairs.extend(((a,b),(b,a),(a,a),(a,a^S),(a,min(a+1,0xffffffff)),(a,0)))
    exe,low,high=(str(Path(x).resolve()) for x in sys.argv[1:])
    got=subprocess.check_output([exe,"--pairs",low,high],text=True,input=''.join(f"{a:x} {b:x}\n" for a,b in pairs)).splitlines()
    ref=[predict(a,b) for a,b in pairs]
    if len(got)!=len(ref):raise ValueError("number of min/max outcomes differs")
    for p,x,y in zip(pairs,got,ref):
        if x!=y:raise ValueError(f"{p} -> {x}, expected {y}")
    rejected=ref.count("reject reject")
    print(f"{len(ref)} pairs / two compiled programs: {len(ref)-rejected} exact min+max pairs, {rejected} explicit reject pairs")
if __name__=="__main__":main()
