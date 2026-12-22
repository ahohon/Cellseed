"""Independent bounded static1 actual entire VP+FP reference (external optional)."""
import argparse
from fractions import Fraction
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/"fp-mov-reference"))
from fp import bind,HalfConstantProgram,Unsupported
from fixtures import words
from test_half_constant import program
from replay import call,build

PINNED="1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c"
POS=((-256,256),(768,256),(-256,-768))
TEX=((0,0),(512,0),(0,512))
TEX_SWAP=((0,0),(0,512),(512,0))
COL=((32,64,96,192),(160,64,96,192),(32,192,96,192))
COL_AMENDED=((16,64,96,192),(176,64,96,192),(16,192,96,192))

def hashcheck(data,wanted):
    assert hashlib.sha256(data).hexdigest()==wanted,"external hash mismatch"

def external(elf):
    blob=elf.read_bytes();hashcheck(blob,PINNED)
    fpo=blob[0x20524:0x20654];vpo=blob[0x20654:0x209b4]
    hashcheck(fpo,"f165111b6526863508df01c673983a88de242432c6adefd1a1725777b24eedd7")
    hashcheck(vpo,"588973cc394cc7a023a4c4de67149847644456b39c899948a57e9401508fb564")
    assert struct.unpack_from(">8I",fpo)==(0x1b5c,6,0x130,3,0x20,0xe0,0x30,0x100)
    assert struct.unpack_from(">8I",vpo)==(0x1b5b,6,0x360,11,0x20,0x2e0,0x60,0x300)
    # Pinned container table: attribute names and constant row index metadata.
    expected=((0x841,"a2v.objCoord"),(0x842,"a2v.color"),(0x843,"a2v.tex"))
    for i,(semantic,name) in enumerate(expected):
        rec=struct.unpack_from(">12I",vpo,32+48*i)
        assert rec[1]==semantic and vpo[rec[4]:].split(b"\0",1)[0].decode()==name
    for i in range(4):
        rec=struct.unpack_from(">12I",vpo,32+48*(4+i))
        assert rec[3]==256+i and vpo[rec[4]:].split(b"\0",1)[0].decode()==f"modelViewProj[{i}]"
    vp=vpo[0x300:0x360];fp=fpo[0x100:0x130]
    hashcheck(vp,"263b2000a7513eba69da0133dd1406d985703d580e4963eba7675242020323c4")
    hashcheck(fp,"56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472")
    return vp,fp,256

def authored():
    # Independently encode the canonical grammar using a different instruction
    # order and distinct constant base from the external microcode.
    def instruction(op,input,constant,out,mask,end=False):
        a=0x401f9c6c
        h=op<<22|constant<<12|input<<8|0x0d
        k=0x8106c083 if op==1 else 0x8106c0c3
        t=0x60400000|mask<<13|0x1f80|out<<2|int(end)
        return words(a,h,k,t)
    base=16
    vp=instruction(1,2,0,7,15)+instruction(1,1,0,1,15)
    for i in range(4):
        vp+=instruction(7,0,base+i,0,1<<(3-i),i==3)
    return vp,program(),base

def prefix(vp):return words(0x00081e9c,0,0,(len(vp)//4)<<18|0x0b80)+vp
def matrix(first,shift,split=False):
    data=struct.pack(">16f",1,0,0,shift,0,1,0,0,0,0,1,0,0,0,0,1)
    if split:return b"".join(words((5<<18)|0x1efc,first+i)+data[i*16:i*16+16] for i in range(4))
    return words((17<<18)|0x1efc,first)+data
def packed(c):return sum(v<<(8*i) for i,v in enumerate(c))
def payload(tex,col):
    return struct.pack(">12i3I",*(v for pair in POS+tex for v in pair),*(packed(c) for c in col))
def as_bits(values):return struct.unpack(">"+str(len(values))+"I",struct.pack(">"+str(len(values))+"f",*values))
def as_float(bits):return struct.unpack(">"+str(len(bits))+"f",struct.pack(">"+str(len(bits))+"I",*bits))
def q(v):
    assert 0<=v<=1
    s=v*255
    assert (s-Fraction(s.numerator//s.denominator))!=Fraction(1,2),"UNORM tie outside profile"
    return int(s+Fraction(1,2))
def pixels(shift,tex,col,rows,p,diagnostic=False):
    expected=bytearray();cpu=bytearray()
    for y in range(4):
        for x in range(4):
            sx=Fraction(2*x+1,2)-2*shift;sy=Fraction(2*y+1,2)
            if sx<0:
                expected.extend((0,0,0,0));cpu.extend((0,0,0,0));continue
            u,v=sx/8,sy/8;weights=(1-u-v,u,v)
            # Direct independent scalar source expressions on authored input.
            if diagnostic:want=tuple(sum(w*Fraction(c[j],256) for w,c in zip(weights,col)) for j in range(4))
            else:
                uu=sum(w*Fraction(t[0],256) for w,t in zip(weights,tex))
                vv=sum(w*Fraction(t[1],256) for w,t in zip(weights,tex))
                want=(0,vv,uu,1)
            want=tuple(q(Fraction(v)) for v in want)
            # Independent CPU VP output raw words + affine interpolation.
            offset=4 if diagnostic else 8
            sample=tuple(sum(w*Fraction(r[offset+j]) for w,r in zip(weights,rows)) for j in range(4))
            actual=sample if diagnostic else p.evaluate(tuple(float(v) for v in sample))
            got=tuple(q(Fraction(v)) for v in actual)
            assert got==want
            expected.extend(want);cpu.extend(got)
    assert cpu==expected
    return bytes(expected)

def rejected(argv):
    res=subprocess.run([str(x) for x in argv],capture_output=True,timeout=15)
    assert res.returncode and not res.stdout, (argv,res.returncode,res.stdout,res.stderr)

def run(root,worker,cc,val,cpu,label,vp,fp,base):
    cmd=root/(label+".cmd");cmd.write_bytes(prefix(vp))
    p=bind(words(0x000408e4,257,0x00040b40,1,0x00041d60,0x02000440),bytes(256)+fp)
    assert isinstance(p,HalfConstantProgram) and p.evaluate((.125,.375,0,1))==(0,.375,.125,1)
    cfile=root/(label+".const");ifile=root/(label+".input")
    cfile.write_bytes(matrix(base,0));ifile.write_bytes(payload(TEX,COL))
    vsrc=call([worker,"vertex",cmd,cfile,ifile])[0].decode("ascii")
    assert "varying0=out7; varying1=out1;" in vsrc
    vert=frag=diag=None
    if cc:
        # Keep all generated modules distinct despite build()'s fixed name.
        vert=build(vsrc,"vert",root,cc,val)
        frag=build(p.glsl(),"frag",root,cc,val)
        pair_path=root/(label+".pair.spv");frag.rename(pair_path);frag=pair_path
        diag=build("#version 450\nlayout(location=1) in vec4 color;\nlayout(location=0) out vec4 target;\nvoid main(){target=color;}\n","frag",root,cc,val)
    scenes=(("identity",Fraction(0),TEX,COL,False),("shift1px",Fraction(1,2),TEX,COL,True),
            ("shift2px",Fraction(1),TEX,COL,False),("tex_swap",Fraction(0),TEX_SWAP,COL,False),
            ("color_mutated",Fraction(0),TEX,COL_AMENDED,False))
    pair_results={};diag_results={}
    for name,shift,tex,col,split in scenes:
        cfile.write_bytes(matrix(base,float(shift),split));ifile.write_bytes(payload(tex,col))
        body,_=call([worker,"cpu",cmd,cfile,ifile])
        rows=tuple(as_float(tuple(int(x,16) for x in row.split())) for row in body.splitlines())
        assert len(rows)==3 and all(len(row)==12 for row in rows)
        # Exact POSITION/COL0/TEX0 word comparison for every vertex.
        wanted=[]
        for (x,y),(u,v),color in zip(POS,tex,col):
            wanted.append((x/256+float(shift),y/256,0,1,*[c/256 for c in color],u/256,v/256,0,1))
        assert tuple(as_bits(r) for r in rows)==tuple(as_bits(r) for r in wanted)
        expected=pixels(shift,tex,col,rows,p)
        pair_results[name]=expected
        if cc:
            raw,info=call([worker,"render",cfile,ifile,vert,frag]+(["--require-cpu"] if cpu else []))
            assert bytes.fromhex(raw.decode())==expected
            print(f"{label} {name}: 36/36 VP words CPU; 16/16 paired VP+FP RGBA8 GPU {info.strip()}")
        if name in ("identity","tex_swap","color_mutated"):
            expected_diag=pixels(shift,tex,col,rows,p,True)
            diag_results[name]=expected_diag
            if cc:
                raw,_=call([worker,"render",cfile,ifile,vert,diag]+(["--require-cpu"] if cpu else []))
                assert bytes.fromhex(raw.decode())==expected_diag
                print(f"{label} {name}: 16/16 separate COL0 diagnostic pixels exact")
    assert pair_results["identity"]==pair_results["color_mutated"]
    assert pair_results["identity"]!=pair_results["tex_swap"]!=pair_results["shift1px"]
    assert diag_results["identity"]==diag_results["tex_swap"]
    assert diag_results["identity"]!=diag_results["color_mutated"]
    # Rejection probes: atomic empty stdout, unchanged code/input state.
    cfile.write_bytes(matrix(base,0));ifile.write_bytes(payload(TEX,COL))
    bad_cmd=root/"bad.cmd";bad_c=root/"bad.const";bad_i=root/"bad.input"
    vbad=[prefix(vp)[:-1],prefix(vp)[:12]+words(0)+prefix(vp)[16:]]
    for i,mask in ((4,0x00800000),(4,0x100),(8,0x80000000),(12,4)):
        code=bytearray(vp);w=struct.unpack_from(">I",code,i)[0];struct.pack_into(">I",code,i,w^mask);vbad.append(prefix(code))
    # First DP4 row index and output mask independently mutated.
    for i,mask in ((36,0x1000),(44,0x2000)):
        code=bytearray(vp);w=struct.unpack_from(">I",code,i)[0];struct.pack_into(">I",code,i,w^mask);vbad.append(prefix(code))
    for raw in vbad:
        bad_cmd.write_bytes(raw);rejected([worker,"cpu",bad_cmd,cfile,ifile])
    for raw in (matrix(base,0)[:-1],matrix(base+1,0),matrix(base,.25),words(0)+matrix(base,0)[4:]):
        bad_c.write_bytes(raw);rejected([worker,"cpu",cmd,bad_c,ifile])
    good_i=payload(TEX,COL)
    for raw in (good_i[:-1],words(0)+good_i[4:],good_i[:24]+words(17)+good_i[28:]):
        bad_i.write_bytes(raw);rejected([worker,"cpu",cmd,cfile,bad_i])
    assert cmd.read_bytes()==prefix(vp) and cfile.read_bytes()==matrix(base,0) and ifile.read_bytes()==good_i
    print(f"{label}: 180/180 exact CPU VP words, 80/80 paired CPU RGBA8 + 48/48 COL0 diagnostic, 15 atomic rejected captures; color/UV/geometry mutation controls PASS")
    return pair_results

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("worker",type=Path);ap.add_argument("--vulkan",nargs=2,metavar=("GLSLANG","SPIRV_VAL"));ap.add_argument("--require-cpu",action="store_true");ap.add_argument("--elf",type=Path);a=ap.parse_args()
    args=a.vulkan or (None,None);worker=a.worker.resolve()
    if a.vulkan:
        body,_=call([worker,"abi-reject"]);assert b"two malformed color ABI" in body
        print(body.decode().strip())
    with tempfile.TemporaryDirectory() as d:
        root=Path(d)
        results=run(root,worker,*args,a.require_cpu,"authored",*authored())
        if a.elf:
            actual=run(root,worker,*args,a.require_cpu,"original_static1",*external(a.elf))
            assert actual==results
            hashcheck(a.elf.read_bytes(),PINNED)
            print("Original static1 full untouched 96-byte VP + 48-byte FP pair passed; same bounded offscreen reference, not original ELF frame")
if __name__=="__main__":main()
