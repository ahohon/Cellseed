"""Bounded exact FLR reference from three genuine static4 fragment instructions."""
import argparse
import hashlib
from fractions import Fraction
from itertools import product
import math
from pathlib import Path
import random
import struct
import tempfile
from fixtures import make,inst_words,swizzle_operand
from fp import bind,decode_floor_instruction,MultiFloorProgram,Unsupported
from replay import execute,call,build
from test_max import mov,output,binding,bits,bitbank,quantum

IDENT=(0,1,2,3)
ELF_SHA="cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7"
WITNESSES={
 0x2550:(439,158,"f2d66b57a15c6e47bd5fe987eb22b070209f27bc4ae4e397d403314c6509275f"),
 0x3b50:(693,256,"e7c39ea8fdf62bdf622aaf95b21c71a5208da4e982d363cc5ea96c880ef36d6f"),
 0x5300:(962,366,"0cad2091f98573beae76ef8f17fd5a932e38dd6ac88bdf199925add6192f06b9")
}
SPECS=((0,1,IDENT,7),(0,2,IDENT,7),(1,0,IDENT,7))

def orig(elf):
    blob=elf.read_bytes();assert hashlib.sha256(blob).hexdigest()==ELF_SHA
    fpo=blob[0x20524:0x269b4]
    assert hashlib.sha256(fpo).hexdigest()=="e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd"
    assert struct.unpack_from(">8I",fpo)==(0x1b5c,6,0x6490,4,0x20,0x140,0x6330,0x160)
    raw=fpo[0x160:0x6490];assert hashlib.sha256(raw).hexdigest()=="3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee"
    pos=insns=literals=0;found={}
    while pos<len(raw):
        assert len(raw)-pos>=16
        buf=raw[pos:pos+16];ins=tuple((u>>16)|((u&65535)<<16) for u in struct.unpack(">4I",buf))
        if pos in WITNESSES:found[pos]=(insns,literals,buf)
        pos+=16;insns+=1
        if not ins[2]&0x80000000 and any(u&3==2 for u in ins[1:]):pos+=16;literals+=1
        if ins[0]&1:break
    assert (pos,insns,literals)==(len(raw),1150,437) and ins[0]&1 and found.keys()==WITNESSES.keys()
    out=[]
    for offset,spec in zip(WITNESSES,SPECS):
        i,l,code=found[offset];assert (i,l,hashlib.sha256(code).hexdigest())==WITNESSES[offset]
        op=decode_floor_instruction(code,end=False)
        assert (op.dst,op.src_reg,op.lanes,op.write_mask)==spec
        print(f"Original static4 FLR +0x{offset:x} instruction{i}, literals-before={l}, R{op.dst}.xyz=floor(R{op.src_reg}.xyz), untouched SHA {WITNESSES[offset][2]}")
        out.append(code)
    return out

def flr(dst,src,lanes=IDENT,mask=15,end=False):
    return inst_words(0x11000000|(mask<<9)|(dst<<1)|int(end),0x1c9c0000|swizzle_operand(lanes)|(src<<2),0x0001c800,0x0001c800)
def reject(fn):
    try:fn()
    except Unsupported:return
    raise AssertionError("invalid FLR accepted")
def oracle(bank,dst,src,lanes,mask):
    return tuple(tuple(float(math.floor(Fraction(bank[src][lanes[j]]))) if i==dst and mask&(1<<j) else bank[i][j]
                       for j in range(4)) for i in range(4))
def pack_reg(v):return struct.pack(">4f",*v)
def sample(i):
    if i==1025:return ((0.,)*4,)*4
    return tuple(tuple((((i*(2*r+1)+73*r+191*l)%1025)-512)/256 for l in range(4)) for r in range(4))
def bound(code,tex=False,coord=0):return bind(binding(tex,coord),bytes(256)+code)
def cpu_controls():
    bank=sample(299);count=0
    for dst,src,mask,lanes in product(range(4),range(4),range(1,16),product(range(4),repeat=4)):
        spec=(dst,src,lanes,mask);op=decode_floor_instruction(flr(*spec),end=False)
        assert (op.dst,op.src_reg,op.lanes,op.write_mask)==spec
        assert bitbank(op.execute(bank))==bitbank(oracle(bank,*spec));count+=1
    assert count==61440
    rng=random.Random(7711)
    for _ in range(16384):
        bank=sample(rng.randrange(1026))
        spec=(rng.randrange(4),rng.randrange(4),tuple(rng.randrange(4) for _ in range(4)),rng.randrange(1,16))
        assert bitbank(decode_floor_instruction(flr(*spec),end=False).execute(bank))==bitbank(oracle(bank,*spec))
    op=decode_floor_instruction(flr(0,1,mask=1),end=False)
    for bad in (None,float('nan'),float('inf'),-float('inf'),2**-149,0.1,1e300,2.00390625,-2.00390625,-0.0):
        b=[[1.]*4,[bad,0.,0.,0.],[0.]*4,[0.]*4]
        reject(lambda:op.execute(b));assert b[0]==[1.]*4 and b[1][0] is bad
    assert op.execute(((.5,1.,2.,-0.),(-.5,0.,0.,0.),(0.,)*4,(0.,)*4))[0][0]==-1
    original=[0x11000200,0x1c9dc804,0x0001c800,0x0001c800];valid=invalid=0
    for i,bit in product(range(4),range(32)):
        c=original.copy();c[i]^=1<<bit
        legal=(i==0 and bit in (1,2,10,11,12)) or (i==1 and (bit in (2,3) or 9<=bit<=16))
        if legal:decode_floor_instruction(inst_words(*c),end=False);valid+=1
        else:reject(lambda:decode_floor_instruction(inst_words(*c),end=False));invalid+=1
    assert (valid,invalid)==(15,113)
    code=mov(0,IDENT,8)+mov(1,IDENT,7)+flr(*SPECS[0])+output(0)
    assert bound(code).evaluate((-.25,.25,1.5,1))==(-1.,0.,1.,1)
    for b in (mov(0,IDENT,8)+mov(1,IDENT,3)+flr(*SPECS[0])+output(0),
              mov(1)+flr(*SPECS[0])+output(0),mov(0)+mov(1,tex=True)+flr(*SPECS[0])+output(0),
              mov(0)+mov(0)+flr(0,0)+output(0),mov(0)+flr(0,0)+output(1),
              mov(0)+flr(0,0,end=True)+output(0),mov(0)+flr(0,0),
              mov(0)+flr(0,0)+inst_words(0x01001e01,0x1c9caa00,0x0001c800,0x0001c800)):
        reject(lambda:bound(b))
    for n in range(len(code)):reject(lambda:bound(code[:n]))
    tex=mov(1,(0,1,0,1),3,True)+flr(2,1,(0,1,0,1))+output(2)
    assert bound(tex,True,1).evaluate((.25,.75,99,99))==(0.,0.,0.,0.)
    reject(lambda:bound(tex,True,0))
    print("FLR 61440 exhaustive register/mask/swizzle combinations, 16384 signed Q8 random vectors, 113 invalid singleton mutations + liveness/domain/coord/trunc atomic PASS")

def fragment_refs(root,args,witness):
    make(root);actual=witness or [flr(*s) for s in SPECS]
    cases=[
        ("real_cross_1",mov(0,IDENT,8)+mov(1,IDENT,7)+actual[0]+output(0),False,0,lambda x,y:(0,0,0,1)),
        ("real_cross_2",mov(0,(0,1,2,0),8)+mov(2,(3,1,0,2),7)+actual[1]+output(0),False,0,lambda x,y:(1,0,0,x)),
        ("real_cross_out1",mov(0,IDENT,7)+mov(1,(0,1,2,1),8)+actual[2]+output(1),False,0,lambda x,y:(0,0,0,y)),
        ("owned_overlap",mov(3)+flr(3,3,(3,1,0,2),5)+output(3),False,0,lambda x,y:(1,y,0,1)),
        ("owned_tex",mov(1,(0,1,0,1),3,True)+flr(2,1,(0,1,0,1))+output(2),True,1,lambda x,y:(0,0,0,0)),
    ]
    for name,code,tex,coord,ref in cases:
        b=root/(name+".bind");m=root/(name+".bin");b.write_bytes(binding(tex,coord));m.write_bytes(bytes(256)+code)
        p=bind(b.read_bytes(),m.read_bytes());assert isinstance(p,MultiFloorProgram)
        samples=[(x/8,y/8,0,1) for y in (1,3,5,7) for x in (1,3,5,7)]
        expected=bytes(quantum(v) for x,y,_,_ in samples for v in ref(x,y))
        got=bytes(quantum(v) for x,y,z,w in samples for v in p.evaluate((y,x,z,w) if tex else (x,y,z,w)))
        assert got==expected,(name,got.hex(),expected.hex())
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,m,worker=args[0],compiler=args[2],validator=args[3],cpu=True)
            assert rgba==expected;print(f"{name}: 16/16 exact GPU RGBA8 {diag.strip()}")
    return 80

def raw_refs(root,args,witness):
    actual=witness or [flr(*s) for s in SPECS]
    variants=tuple((f"actual_{i}",raw,spec) for i,(raw,spec) in enumerate(zip(actual,SPECS)))+(
        ("overlap_reverse",flr(3,3,(3,2,1,0),5),(3,3,(3,2,1,0),5)),
        ("full_cross",flr(2,0,(1,0,3,2)),(2,0,(1,0,3,2),15)))
    if args:
        _,worker,cc,val=args
        operands=root/"operands.be32";operands.write_bytes(b"".join(pack_reg(r) for i in range(1026) for r in sample(i)))
        for reg in range(4):
            text="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;vec4 r=uintBitsToFloat(operands[4*i+REG]);values[i]=floatBitsToUint(r);}
""".replace("REG",str(reg))
            spv=build(text,"comp",root,cc,val);out=root/f"identity-{reg}.be32"
            call([worker,spv,out,operands]);assert out.read_bytes()==b"".join(pack_reg(sample(i)[reg]) for i in range(1026))
        print("Independent input identity control: 16416/16416 uploaded raw binary32 words exact")
    for label,raw,spec in variants:
        op=decode_floor_instruction(raw,end=False);dst,src,lanes,mask=spec
        assert (op.dst,op.src_reg,op.lanes,op.write_mask)==spec
        expected=b"".join(pack_reg(oracle(sample(i),*spec)[dst]) for i in range(1026))
        assert b"".join(pack_reg(op.execute(sample(i))[dst]) for i in range(1026))==expected
        if args:
            _,worker,cc,val=args
            text="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
 vec4 r0=uintBitsToFloat(operands[4*i]),r1=uintBitsToFloat(operands[4*i+1]),
      r2=uintBitsToFloat(operands[4*i+2]),r3=uintBitsToFloat(operands[4*i+3]);
 """+op.glsl_statement()+f" values[i]=floatBitsToUint(r{dst});"+"\n}"
            spv=build(text,"comp",root,cc,val);out=root/f"{label}.be32"
            report,_=call([worker,spv,out,operands]);assert out.read_bytes()==expected,label
            print(f"{label}: 1026 x4 exact raw FLR binary32 words Vulkan {report.decode().strip()}")
    return len(variants)*1026*4

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=4,metavar=("FRAGMENT_WORKER","RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    witness=orig(p.elf) if p.elf else None;cpu_controls()
    with tempfile.TemporaryDirectory() as d:
        counts=fragment_refs(Path(d),p.vulkan,witness),raw_refs(Path(d),p.vulkan,witness)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print(f"FLR {counts[0]} reference RGBA8 pixels; {counts[1]} exact selected raw IEEE words; "+("original source and FLR bytes unchanged; " if witness else "owned fixture; ")+"not whole original shader/game")
if __name__=="__main__":main()
