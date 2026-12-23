"""Bounded exact FRC tests from genuine static4 fragment instruction."""
import argparse
from fractions import Fraction
from itertools import product
import hashlib
import math
from pathlib import Path
import random
import struct
import tempfile
from fixtures import make,words,inst_words,swizzle_operand
from fp import bind,decode_frc_instruction,FractionProgram,Unsupported
from replay import execute,call,build

IDENT=(0,1,2,3)
ELF_SHA="cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7"
INST_SHA="a8d49880a45b06a71ad6e951de1b1b3cf641f295e864763d59499228c6c39330"
def original(elf):
    blob=elf.read_bytes();assert hashlib.sha256(blob).hexdigest()==ELF_SHA
    fpo=blob[0x20524:0x269b4]
    assert hashlib.sha256(fpo).hexdigest()=="e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd"
    assert struct.unpack_from(">8I",fpo)==(0x1b5c,6,0x6490,4,0x20,0x140,0x6330,0x160)
    raw=fpo[0x160:0x6490]
    assert hashlib.sha256(raw).hexdigest()=="3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee"
    # Structural instruction-boundary walk using pinned compiler layout:
    # flow-control rows have no literal slot; a constant source tag in
    # non-flow rows consumes a second 16-byte slot. No other opcode
    # semantics are admitted here. The terminal boundary must be exact.
    pos=insns=literals=0;witness_boundary=None
    while pos<len(raw):
        assert len(raw)-pos>=16
        ins=tuple((u>>16)|((u&65535)<<16) for u in struct.unpack_from(">4I",raw,pos))
        if pos==0x48b0:witness_boundary=(insns,literals)
        pos+=16;insns+=1
        if not ins[2]&0x80000000 and any(u&3==2 for u in ins[1:]):
            pos+=16;literals+=1
        if ins[0]&1:break
    assert (pos,insns,literals,witness_boundary)==(len(raw),1150,437,(842,321)) and ins[0]&1
    instruction=raw[0x48b0:0x48c0]
    assert hashlib.sha256(instruction).hexdigest()==INST_SHA
    op=decode_frc_instruction(instruction,end=False)
    assert op.lanes==IDENT and op.write_mask==1
    assert op.execute((-1.25,1,2,3))==(.75,1,2,3)
    print("Original public static4 FRC ucode+0x48b0 instruction842 (321 earlier constant slots) decoded untouched; source ELF/FPO/ucode/instruction SHA pinned")
    return instruction

def mov(lanes,mask=15,tex=False):
    return inst_words((0x01008000 if tex else 0x01002000)|(mask<<9),0x1c9c0001|swizzle_operand(lanes),
                      0x0001c800,0x3fe1c800)
def frc(lanes=IDENT,mask=15,end=True):
    return inst_words(0x10000000|(mask<<9)|int(end),0x1c9c0000|swizzle_operand(lanes),0x0001c800,0x0001c800)
def reject(f):
    try:f()
    except Unsupported:return
    raise AssertionError("invalid FRC accepted")
def ideal(register,lanes,mask):
    return tuple(Fraction(register[lanes[i]])-math.floor(Fraction(register[lanes[i]])) if mask&(1<<i) else register[i] for i in range(4))
def pack_vec(v):
    return struct.pack(">4f",*[float(x) for x in v])
def quant(v):
    s=Fraction(v)*255
    assert 0<=v<=1 and s-int(s)!=Fraction(1,2)
    return int(s+Fraction(1,2))
def binding(tex=False,coord=0):
    return words(0x000408e4,257,*((0x00040b40,coord) if tex else ()),0x00041d60,0x02000440)

def fragment_refs(root,args,witness):
    make(root)
    observed=frc(mask=1) if witness is None else bytes([witness[0],witness[1]|1])+witness[2:]
    assert witness is None or sum(a!=b for a,b in zip(witness,observed))==1
    cases=(
        ("observed_mask_x",mov((0,1,2,3)),observed,False,0,lambda x,y:(x,y,0,1)),
        ("full_identity",mov(IDENT),frc(),False,0,lambda x,y:(x,y,0,0)),
        ("overlap_swizzle",mov(IDENT),frc((1,0,3,2),5),False,0,lambda x,y:(y,y,0,1)),
        ("partial_mov_live",mov((0,1,2,3),3),frc((1,0,0,1),12),False,0,lambda x,y:(x,y,x,y)),
        ("tex_only_xy",mov((0,1,0,1),3,True),frc((1,0,1,0)),True,1,lambda x,y:(x,y,x,y)),
    )
    for name,first,second,tex,coord,ref in cases:
        b=root/(name+".bind");m=root/(name+".bin");b.write_bytes(binding(tex,coord));m.write_bytes(bytes(256)+first+second)
        p=bind(b.read_bytes(),m.read_bytes());assert isinstance(p,FractionProgram)
        samples=[(x/8,y/8,0,1) for y in (1,3,5,7) for x in (1,3,5,7)]
        expected=bytes(quant(v) for x,y,_,_ in samples for v in ref(x,y))
        assert bytes(quant(v) for x,y,z,w in samples for v in p.evaluate((y,x,z,w) if tex else (x,y,z,w)))==expected
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,m,worker=args[0],compiler=args[2],validator=args[3],cpu=True)
            assert rgba==expected;print(f"{name}: 16/16 exact GPU RGBA8 {diag.strip()}")
    if args:
        worker,_,cc,val=args
        # Original isolated instruction with actual negative x and untouched
        # y/z/w. This intentionally authored input transformation tests FRC,
        # not a claim about the full original program or its producer VP.
        vsrc=call([worker,"vertex",root/"vp.bin","col0"])[0].decode()
        needle="varying0=o1;"
        assert vsrc.count(needle)==1
        vsrc=vsrc.replace(needle,"varying0=vec4(o1.x*2.0-1.125,o1.yzw);")
        p=bind(binding(),bytes(256)+mov(IDENT)+observed)
        vs=build(vsrc,"vert",root,cc,val);fs=build(p.glsl(),"frag",root,cc,val)
        out,diag=call([worker,"render",vs,fs,"--require-cpu"])
        expected=bytes(quant(z) for y in (1,3,5,7) for x in (1,3,5,7)
                       for z in ideal((x/4-1.125,y/8,0,1),IDENT,1))
        assert bytes.fromhex(out.decode())==expected
        print(f"observed_mask_x signed authored producer: 16/16 exact GPU RGBA8 {diag.strip()}")
    return 80+(16 if args else 0)

def vectors():
    for i in range(1025):
        yield ((i-512)/256,((i*37)%1025-512)/256,((i*13)%1025-512)/256,(512-i)/256)
    yield (-0.0,0.0,-0.0,0.0)
def raw_refs(root,args,witness):
    observed=frc(mask=1) if witness is None else bytes([witness[0],witness[1]|1])+witness[2:]
    variants=(("observed",observed,IDENT,1),("identity",frc(),IDENT,15),
              ("masked_reverse",frc((3,2,1,0),5),(3,2,1,0),5),
              ("repeated",frc((2,2,2,2),15),(2,2,2,2),15),
              ("mixed",frc((1,0,3,2),10),(1,0,3,2),10))
    for label,raw,lanes,mask in variants:
        op=decode_frc_instruction(raw,end=True)
        expected=b"".join(pack_vec(ideal(v,lanes,mask)) for v in vectors())
        assert b"".join(pack_vec(op.execute(v)) for v in vectors())==expected
        if args:
            _,worker,cc,val=args
            # Reuse the production FRC GLSL statement; independent host
            # oracle compares IEEE words. Exact signed grid input generated
            # algorithmically, not supplied by the CPU result.
            stmt=op.glsl_statement()
            source="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
void main(){
  uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
  vec4 r0;
  if(i==1025u)r0=vec4(uintBitsToFloat(0x80000000u),0,uintBitsToFloat(0x80000000u),0);
  else r0=vec4(int(i)-512,int(i*37u%1025u)-512,int(i*13u%1025u)-512,512-int(i))/256.0;
  """+stmt+"""
  values[i]=floatBitsToUint(r0);
}
"""
            spv=build(source,"comp",root,cc,val);file=root/(label+".be32")
            out,_=call([worker,spv,file]);assert file.read_bytes()==expected,(label, next((i for i,(a,b) in enumerate(zip(file.read_bytes(),expected)) if a!=b),None))
            print(f"{label}: 1026 x4 raw binary32 words exact Vulkan {out.decode().strip()}")
    return len(variants)*1026*4

def cpu_controls():
    reg=(-1.5,.25,1.125,-1.75)
    for lanes,mask in product(product(range(4),repeat=4),range(1,16)):
        op=decode_frc_instruction(frc(lanes,mask),end=True)
        assert op.lanes==lanes and op.write_mask==mask and pack_vec(op.execute(reg))==pack_vec(ideal(reg,lanes,mask))
    rng=random.Random(7410)
    for _ in range(16384):
        sample=tuple(rng.randint(-512,512)/256 for _ in range(4))
        lanes=tuple(rng.randrange(4) for _ in range(4));mask=rng.randrange(1,16)
        op=decode_frc_instruction(frc(lanes,mask),end=True);assert pack_vec(op.execute(sample))==pack_vec(ideal(sample,lanes,mask))
    for bad in (None,float("nan"),float("inf"),-float("inf"),0.1,2.00390625,-2.00390625,1e300):
        v=[bad,0,1,-1];reject(lambda:decode_frc_instruction(frc(),end=True).execute(v))
        assert v[0] is bad and v[1:]==[0,1,-1]
    # Untouched undefined or non-grid lanes are not read by opcode.
    assert decode_frc_instruction(frc((1,1,1,1),1),end=True).execute((None,-.25,9,0))==(.75,-.25,9,0)
    valid=invalid=0;original=[0x10000201,0x1c9dc800,0x0001c800,0x0001c800]
    for i in range(4):
        for bit in range(32):
            changed=original.copy();changed[i]^=1<<bit
            if (i==0 and 10<=bit<=12) or (i==1 and 9<=bit<=16):
                decode_frc_instruction(inst_words(*changed),end=True);valid+=1
            else:
                reject(lambda:decode_frc_instruction(inst_words(*changed),end=True));invalid+=1
    assert (valid,invalid)==(11,117)
    partial=bytes(256)+mov(IDENT,3)
    for bad in (frc((2,0,0,0)),frc((0,1,0,1),1),frc(end=False)):
        reject(lambda:bind(binding(),partial+bad))
    for n in range(16):
        reject(lambda:decode_frc_instruction(frc()[:n],end=True))
        reject(lambda:bind(binding(),partial+frc()[:n]))
    tex=bytes(256)+mov((0,1,0,1),3,True)+frc((1,0,1,0))
    assert bind(binding(True,1),tex).evaluate((-.25,1.25,99,99))==(.25,.75,.25,.75)
    reject(lambda:bind(binding(True,0),tex))
    print("FRC 3840 exhaustive masks/swizzles, 16384 signed vectors, 117 invalid singleton mutations + non-grid/liveness/coord/truncation atomic PASS")

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=4,metavar=("FRAGMENT_WORKER","RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    witness=original(p.elf) if p.elf else None
    cpu_controls()
    with tempfile.TemporaryDirectory() as d:
        counts=fragment_refs(Path(d),p.vulkan,witness),raw_refs(Path(d),p.vulkan,witness)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print(f"FRC {counts[0]} reference RGBA8 pixels; {counts[1]} exact signed-grid raw IEEE words; source unchanged, only END bit isolated; not whole original shader/game")
if __name__=="__main__":main()
