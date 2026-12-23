"""Actual public static4 masked multi-register MIN reference tests."""
import argparse
from itertools import product
import hashlib
import math
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from fixtures import make,words,inst_words,swizzle_operand
from fp import bind,decode_min_instruction,MultiMinProgram,Unsupported
from replay import execute,call,build

IDENT=(0,1,2,3)
ELF_SHA="cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7"
WITNESSES={0xb20:"56d99a980f078d68d45edf1ad6888b7b1961bd85754c2bf917ca67ef7a553a27",
           0xb90:"6bd1bbdd7d5516c229ff31701aeb2da4cc522815114fe2758604de17a0326a53",
           0x1750:"9d2aba6cecd1332e5559136f59a825f47a5d6623ec98435b27bb5dc228f8832e"}
def orig(elf):
    blob=elf.read_bytes();assert hashlib.sha256(blob).hexdigest()==ELF_SHA
    fpo=blob[0x20524:0x269b4]
    assert hashlib.sha256(fpo).hexdigest()=="e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd"
    assert struct.unpack_from(">8I",fpo)==(0x1b5c,6,0x6490,4,0x20,0x140,0x6330,0x160)
    raw=fpo[0x160:0x6490];assert hashlib.sha256(raw).hexdigest()=="3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee"
    pos=insns=literals=0;found={}
    while pos<len(raw):
        assert len(raw)-pos>=16
        ins=tuple((u>>16)|((u&65535)<<16) for u in struct.unpack_from(">4I",raw,pos))
        if pos in WITNESSES:found[pos]=(insns,literals,raw[pos:pos+16])
        pos+=16;insns+=1
        if not ins[2]&0x80000000 and any(u&3==2 for u in ins[1:]):pos+=16;literals+=1
        if ins[0]&1:break
    assert (pos,insns,literals)==(len(raw),1150,437) and ins[0]&1 and found.keys()==WITNESSES.keys()
    out=[]
    for offset in WITNESSES:
        index,lits,instruction=found[offset]
        assert hashlib.sha256(instruction).hexdigest()==WITNESSES[offset]
        op=decode_min_instruction(instruction,end=False)
        print(f"Original static4 MIN microcode+0x{offset:x} instruction{index} literals-before={lits}, R{op.dst} mask={op.write_mask:x}, R{op.lhs_reg}/R{op.rhs_reg}; unchanged SHA {WITNESSES[offset]}")
        out.append(instruction)
    first=decode_min_instruction(out[0],end=False)
    assert (first.dst,first.lhs_reg,first.rhs_reg,first.lhs,first.rhs,first.write_mask)==(0,1,2,IDENT,IDENT,8)
    return out

def mov(dst,lanes=IDENT,mask=15,tex=False):
    return inst_words((0x01008000 if tex else 0x01002000)|(mask<<9)|(dst<<1),
                      0x1c9c0001|swizzle_operand(lanes),0x0001c800,0x3fe1c800)
def minop(dst,a,b,lhs=IDENT,rhs=IDENT,mask=15,end=True):
    return inst_words(0x08000000|(mask<<9)|(dst<<1)|int(end),0x1c9c0000|swizzle_operand(lhs)|(a<<2),
                      swizzle_operand(rhs)|(b<<2),0x0001c800)
def terminal(raw):
    changed=bytes([raw[0],raw[1]|1])+raw[2:]
    assert sum(a!=b for a,b in zip(raw,changed))==1
    return changed
def reject(f):
    try:f()
    except Unsupported:return
    raise AssertionError("invalid MIN accepted")
def bits(v):return struct.unpack(">I",struct.pack(">f",v))[0]
def value(w):return struct.unpack(">f",struct.pack(">I",w))[0]
def key(w):return ~w&0xffffffff if w>>31 else w|0x80000000
def choose(a,b):
    # Independent IEEE finite-normal monotonic bit ordering. Opposite zero
    # signs are explicitly not part of the proof.
    assert not (a^b==0x80000000 and not a&0x7fffffff)
    return a if key(a)<=key(b) else b
def oracle(bank,dst,a,b,lhs,rhs,mask):
    return tuple(tuple(choose(bank[a][lhs[j]],bank[b][rhs[j]]) if i==dst and mask&(1<<j) else bank[i][j]
                       for j in range(4)) for i in range(4))
def bitbank(bank):return tuple(tuple(bits(v) for v in reg) for reg in bank)
def floatbank(bank):return tuple(tuple(value(w) for w in reg) for reg in bank)
def quantum(v):
    assert 0<=v<=1
    s=v*255;assert s-int(s)!=.5
    return math.floor(s+.5)
def binding(tex=False,coord=0):return words(0x000408e4,257,*((0x00040b40,coord) if tex else ()),0x00041d60,0x02000440)

def fragment_refs(root,args,witness):
    make(root)
    observed=terminal(witness[0]) if witness else minop(0,1,2,mask=8)
    # Three actual input temporaries are explicitly initialized before the
    # original masked MIN. Inputs are owned fixture only, not the original
    # shader's earlier 139 instructions.
    cases=(
      ("observed_w",mov(0,IDENT,7)+mov(1,(0,1,2,0),8)+mov(2,(0,1,2,1),8)+observed,False,0,lambda x,y:(x,y,0,min(x,y))),
      ("observed_x",mov(0,IDENT,14)+mov(1,IDENT,1)+mov(2,IDENT,2)+
         (terminal(witness[1]) if witness else minop(0,1,2,IDENT,(1,1,1,1),1)),False,0,lambda x,y:(min(x,y),y,0,1)),
      ("same_register_overlap",mov(0,IDENT)+mov(1,(1,0,3,2))+minop(0,0,1,(3,1,0,2),(2,0,1,3),15),False,0,lambda x,y:(1,y,x,0)),
      ("two_temp_full",mov(1,IDENT)+mov(2,(1,0,3,2))+minop(0,1,2),False,0,lambda x,y:(min(x,y),min(x,y),0,0)),
      ("tex2_partial",mov(1,(0,1,0,1),3,True)+mov(2,(1,0,1,0),3,True)+minop(0,1,2,(0,1,0,1),(0,1,1,0)),True,1,lambda x,y:(min(x,y),min(x,y),y,x)),
    )
    # Derive exact golden for genuine second witness swizzle from raw known
    # data: src1 0x0000aa08 selects y,y,y,y, so initialize R2.y with y.
    for name,code,tex,coord,ref in cases:
        b=root/(name+".bind");m=root/(name+".bin");b.write_bytes(binding(tex,coord));m.write_bytes(bytes(256)+code)
        p=bind(b.read_bytes(),m.read_bytes());assert isinstance(p,MultiMinProgram)
        samples=[(x/8,y/8,0,1) for y in (1,3,5,7) for x in (1,3,5,7)]
        expected=bytes(quantum(v) for x,y,_,_ in samples for v in ref(x,y))
        got=bytes(quantum(v) for x,y,z,w in samples for v in p.evaluate((y,x,z,w) if tex else (x,y,z,w)))
        assert got==expected,(name,got.hex(),expected.hex())
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,m,worker=args[0],compiler=args[2],validator=args[3],cpu=True)
            assert rgba==expected;print(f"{name}: 16/16 exact GPU readback; {diag.strip()}")
    return 80

def raw_bank(i):
    if i==1025:return ((0x80000000,)*4,)*4
    if i==1023:return tuple(tuple(0x80000000 if (r+l)%2 else 0x3f800000 for l in range(4)) for r in range(4))
    if i==1024:return tuple(tuple(0 if (r+l)%2 else 0xbf800000 for l in range(4)) for r in range(4))
    rows=[]
    for r in range(4):
        row=[]
        for l in range(4):
            q=(((i+1)*0x9e3779b9)^((r+1)*0x85ebca6b)^((l+1)*0xc2b2ae35))&0xffffffff
            if i%17==0:q=(((i+1)*0x9e3779b9)^((l+1)*0xc2b2ae35))&0xffffffff
            row.append((q&0x807fffff)|((((q>>23)%254)+1)<<23))
        rows.append(tuple(row))
    return tuple(rows)
def raw_refs(root,args,witness):
    raws=[terminal(x) for x in witness] if witness else [minop(0,1,2,mask=8),minop(0,1,2,IDENT,(1,1,1,1),1),minop(0,3,0,(3,3,3,3),IDENT,1)]
    variants=(
      ("actual_w",raws[0],(0,1,2,IDENT,IDENT,8)),
      ("actual_x",raws[1],(0,1,2,IDENT,(1,1,1,1),1)),
      ("actual_overlap",raws[2],(0,3,0,(3,3,3,3),(0,1,2,3),1)),
      ("full_other_dst",minop(3,3,1,(3,2,1,0),(1,3,0,2)),(3,3,1,(3,2,1,0),(1,3,0,2),15)),
      ("full_two_sources",minop(2,0,1),(2,0,1,IDENT,IDENT,15)),
    )
    if args:
        _,worker,cc,val=args
        operands=root/"operands.be32"
        operands.write_bytes(b"".join(struct.pack(">16I",*(w for r in raw_bank(i) for w in r)) for i in range(1026)))
        for reg in range(4):
            identity_source="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
 vec4 r=uintBitsToFloat(operands[4*i+REG]);values[i]=floatBitsToUint(r);}
""".replace("REG",str(reg))
            spv=build(identity_source,"comp",root,cc,val);file=root/(f"identity-{reg}.be32")
            call([worker,spv,file,operands])
            assert file.read_bytes()==b"".join(struct.pack(">4I",*raw_bank(i)[reg]) for i in range(1026))
        print("Independent Vulkan identity input control: 16416/16416 uploaded operand IEEE words exact incl signed zero")
        bad=root/"bad-operands.be32";bad.write_bytes(operands.read_bytes()[:-1]);no_output=root/"bad-output.be32"
        denied=subprocess.run([str(worker),str(spv),str(no_output),str(bad)],capture_output=True,timeout=10)
        assert denied.returncode and not denied.stdout and not no_output.exists()
        print("Truncated raw operand buffer rejected before GPU dispatch/output")

    for label,raw,spec in variants:
        op=decode_min_instruction(raw,end=True);dst,a,b,lhs,rhs,mask=spec
        assert (op.dst,op.lhs_reg,op.rhs_reg,op.lhs,op.rhs,op.write_mask)==spec,(label,op,spec)
        expected=[]
        for i in range(1026):
            bank=raw_bank(i);out=oracle(bank,*spec)
            assert bitbank(op.execute(floatbank(bank)))==out
            expected.extend(out[dst])
        expected=struct.pack(">"+str(len(expected))+"I",*expected)
        if args:
            _,worker,cc,val=args
            stmt=op.glsl_statement()
            # Upload raw independently generated *operands*, never the
            # expected output. This avoids a host shader compiler folding
            # integer-to-float signed-zero literals incorrectly in generated
            # input branches (detected by a separate identity probe).
            source="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){
 uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
 vec4 r0=uintBitsToFloat(operands[4*i]),r1=uintBitsToFloat(operands[4*i+1]),
      r2=uintBitsToFloat(operands[4*i+2]),r3=uintBitsToFloat(operands[4*i+3]);
 """+stmt+f" values[i]=floatBitsToUint(r{dst});"+"\n}"
            spv=build(source,"comp",root,cc,val);file=root/(label+".be32")
            out,_=call([worker,spv,file,operands]);gpu=file.read_bytes()
            if gpu!=expected:
                bad=[(k//4,hex(a),hex(b)) for k,(a,b) in enumerate(zip(struct.unpack(">"+str(len(gpu)//4)+"I",gpu),struct.unpack(">"+str(len(expected)//4)+"I",expected))) if a!=b]
                raise AssertionError((label,bad[:12]))
            print(f"{label}: 1026 x4 exact raw MIN binary32 words Vulkan {out.decode().strip()}")
    return len(variants)*1026*4

def cpu_controls():
    rng=random.Random(7508)
    for _ in range(16384):
        bank=raw_bank(rng.randrange(1026));dst,a,b=(rng.randrange(4) for _ in range(3))
        lhs,rhs=(tuple(rng.randrange(4) for _ in range(4)) for _ in range(2));mask=rng.randrange(1,16);spec=(dst,a,b,lhs,rhs,mask)
        op=decode_min_instruction(minop(*spec),end=True)
        assert bitbank(op.execute(floatbank(bank)))==oracle(bank,*spec)
    # All register triples and masks with distinct overlapping swizzles.
    bank=raw_bank(8)
    for dst,a,b,mask in product(range(4),range(4),range(4),range(1,16)):
        lhs=(3,2,1,0);rhs=(1,3,0,2);spec=(dst,a,b,lhs,rhs,mask)
        op=decode_min_instruction(minop(*spec),end=True);assert bitbank(op.execute(floatbank(bank)))==oracle(bank,*spec)
    # Atomic invalid source reads.
    op=decode_min_instruction(minop(0,1,2,mask=1),end=True)
    for bad in (None,float("nan"),float("inf"),-float("inf"),2**-149,0.1,1e300):
        bank=[[.5]*4,[bad,0,0,0],[1,1,1,1],[0,0,0,0]]
        reject(lambda:op.execute(bank));assert bank[0]==[.5]*4 and bank[1][0] is bad
    reject(lambda:op.execute([[.5]*4,[-0.0]*4,[0.0]*4,[0]*4]))
    assert bits(op.execute([[1]*4,[-0.0]*4,[-0.0]*4,[0]*4])[0][0])==0x80000000
    assert bits(op.execute([[1]*4,[0.0]*4,[0.0]*4,[0]*4])[0][0])==0
    original=[0x08001001,0x1c9dc804,0x0001c808,0x0001c800];valid=invalid=0
    for i,bit in product(range(4),range(32)):
        changed=original.copy();changed[i]^=1<<bit
        accepted=(i==0 and bit in (1,2,9,10,11)) or (i in (1,2) and (bit in (2,3) or 9<=bit<=16))
        if accepted:decode_min_instruction(inst_words(*changed),end=True);valid+=1
        else:reject(lambda:decode_min_instruction(inst_words(*changed),end=True));invalid+=1
    assert (valid,invalid)==(25,103)
    def bound(code,tex=False,coord=0):return bind(binding(tex,coord),bytes(256)+code)
    valid_code=mov(0,IDENT,7)+mov(1,(0,1,2,0),8)+mov(2,(0,1,2,1),8)+minop(0,1,2,mask=8)
    for bad in (mov(0)+mov(0)+minop(0,0,0),mov(1)+mov(2,IDENT,1)+minop(0,1,2),
                mov(1)+mov(2)+minop(0,1,2,mask=1),mov(1)+mov(2,tex=True)+minop(0,1,2),
                mov(1)+mov(2)+minop(1,1,2),mov(1)+mov(2)+minop(0,1,2,end=False)):
        reject(lambda:bound(bad))
    for n in range(len(valid_code)):reject(lambda:bound(valid_code[:n]))
    tex=mov(1,(0,1,0,1),3,True)+mov(2,(1,0,1,0),3,True)+minop(0,1,2,(0,1,0,1),(0,1,1,0))
    assert bound(tex,True,1).evaluate((.25,.75,99,99))==(.25,.25,.25,.75)
    reject(lambda:bound(tex,True,0))
    print("MIN 960 register/mask cases +16384 random finite-normal vectors; 103 mutated encoding rejects and liveness/domain/coord/trunc atomic PASS")

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=4,metavar=("FRAGMENT_WORKER","RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    witness=orig(p.elf) if p.elf else None;cpu_controls()
    with tempfile.TemporaryDirectory() as d:
        counts=fragment_refs(Path(d),p.vulkan,witness),raw_refs(Path(d),p.vulkan,witness)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print(f"MIN {counts[0]} reference RGBA8 pixels; {counts[1]} exact selected raw IEEE words; "+("original source unchanged, only END bit isolated; " if witness else "owned fixture; ")+"not whole original shader/game")
if __name__=="__main__":main()
