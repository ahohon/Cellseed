"""Canonical three-register MAD exact Q8 reference from genuine static4 rows."""
import argparse
import hashlib
from fractions import Fraction
from itertools import product
from pathlib import Path
import random
import struct
import tempfile
from fixtures import make,inst_words,swizzle_operand
from fp import bind,decode_mad_instruction,MultiMadProgram,Unsupported
from replay import execute,call,build
from test_max import mov,output,binding,bitbank,quantum
from test_flr import sample,pack_reg

IDENT=(0,1,2,3); REP0=(0,)*4; REP1=(1,)*4; REP2=(2,)*4; REP3=(3,)*4
ELF_SHA="cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7"
WITNESSES={
 0x2c20:(519,187,"b90aeefb27bbcf7f964ebf3e83d5f086ad7e40a5aab88f75cab00e46e5cf9b1e"),
 0x2c50:(522,187,"1381f62de35c775a7392bcedfbedf786ba334eacdbae8e04dfe28382debf8bbd"),
 0x48a0:(841,321,"f9fc48b5551530bd322b0e504ce53af58cbf52551be66d1bc5e6a944d0d1bed5"),
 0x6260:(1141,433,"e76e5cf51ccbd5adc49444c42c3d06b9436a939efccabcd77865374b3758e535"),
}
SPECS=((1,3,0,3,REP0,REP0,IDENT,2),(2,2,3,0,REP0,REP0,REP2,8),
       (3,3,3,1,REP1,IDENT,IDENT,8),(0,0,0,1,REP3,IDENT,IDENT,7))
OWNED=(3,1,2,3,IDENT,IDENT,IDENT,15)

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
        op=decode_mad_instruction(code,end=False)
        assert spec_of(op)==spec
        print(f"Original static4 MAD +0x{offset:x} instruction{i}, literals-before={l}, R{op.dst} mask={op.write_mask:x}, R{op.a_reg}/R{op.b_reg}/R{op.c_reg}; unchanged SHA {WITNESSES[offset][2]}")
        out.append(code)
    return out

def mad(dst,r0,r1,r2,a=IDENT,b=IDENT,c=IDENT,mask=15,end=False):
    return inst_words(0x04000000|(mask<<9)|(dst<<1)|int(end),0x1c9c0000|swizzle_operand(a)|(r0<<2),
                      swizzle_operand(b)|(r1<<2),swizzle_operand(c)|(r2<<2))
def spec_of(op):
    return (op.dst,op.a_reg,op.b_reg,op.c_reg,op.a,op.b,op.c,op.write_mask)
def reject(fn):
    try:fn()
    except Unsupported:return
    raise AssertionError("invalid MAD accepted")
def f32(v):return struct.unpack(">f",struct.pack(">f",v))[0]
def oracle(bank,dst,r0,r1,r2,a,b,c,mask):
    def lane(j):
        x,y,z=(Fraction(bank[r][sw[j]]) for r,sw in ((r0,a),(r1,b),(r2,c)))
        product=x*y;total=product+z
        fp=f32(float(product));unfused=f32(fp+float(z));fused=f32(float(total))
        assert Fraction(fp)==product and Fraction(unfused)==total and fused==unfused
        return float(total)
    return tuple(tuple(lane(j) if i==dst and mask&(1<<j) else bank[i][j]
                       for j in range(4)) for i in range(4))
def bound(code,tex=False,coord=0):return bind(binding(tex,coord),bytes(256)+code)
def cpu_controls():
    bank=sample(377);count=0
    for dst,r0,r1,r2,mask in product(range(4),range(4),range(4),range(4),range(1,16)):
        spec=(dst,r0,r1,r2,(3,1,0,2),(1,3,2,0),(2,0,3,1),mask);op=decode_mad_instruction(mad(*spec),end=False)
        assert spec_of(op)==spec and bitbank(op.execute(bank))==bitbank(oracle(bank,*spec));count+=1
    assert count==3840
    count=0
    for slot,lanes in product(range(3),product(range(4),repeat=4)):
        sw=[IDENT,(3,2,1,0),(1,3,0,2)];sw[slot]=lanes
        spec=(0,0,1,2,*sw,15);op=decode_mad_instruction(mad(*spec),end=False)
        assert spec_of(op)==spec and bitbank(op.execute(bank))==bitbank(oracle(bank,*spec));count+=1
    assert count==768
    rng=random.Random(7904)
    for _ in range(16384):
        bank=sample(rng.randrange(1026))
        spec=(*[rng.randrange(4) for i in range(4)],*[tuple(rng.randrange(4) for _ in range(4)) for i in range(3)],rng.randrange(1,16))
        assert bitbank(decode_mad_instruction(mad(*spec),end=False).execute(bank))==bitbank(oracle(bank,*spec))
    edge=(-2.,-511/256,-1.,-1/256,0.,1/256,1.,511/256,2.)
    op=decode_mad_instruction(mad(0,1,2,3,mask=1),end=False)
    for x,y,z in product(edge,repeat=3):
        bank=((.5,1.,2.,3.),(x,0.,0.,0.),(y,0.,0.,0.),(z,0.,0.,0.))
        assert bitbank(op.execute(bank))==bitbank(oracle(bank,0,1,2,3,IDENT,IDENT,IDENT,1))
    for src,bad in product((1,2,3),(None,float('nan'),float('inf'),-float('inf'),2**-149,0.1,1e300,2.00390625,-2.00390625,-0.0)):
        b=[[1.]*4,[0.]*4,[0.]*4,[0.]*4];b[src][0]=bad
        reject(lambda:op.execute(b));assert b[0]==[1.]*4 and b[src][0] is bad
    original=[0x04000200,0x1c9dc804,0x0001c808,0x0001c80c];valid=invalid=0
    for i,bit in product(range(4),range(32)):
        c=original.copy();c[i]^=1<<bit
        legal=(i==0 and bit in (1,2,10,11,12)) or (i>0 and (bit in (2,3) or 9<=bit<=16))
        if legal:decode_mad_instruction(inst_words(*c),end=False);valid+=1
        else:reject(lambda:decode_mad_instruction(inst_words(*c),end=False));invalid+=1
    assert (valid,invalid)==(35,93)
    code=mov(1)+mov(3,(0,2,2,3),3)+mov(0,(1,0,2,3),1)+mad(*SPECS[0])+output(1)
    assert bound(code).evaluate((.25,.75,0.,1.))==(.25,.1875,0.,1.)
    for b in (mov(1)+mov(3,IDENT,1)+mov(0)+mad(*SPECS[0])+output(1),
              mov(3)+mov(0)+mad(*SPECS[0])+output(1),
              mov(1)+mov(3,tex=True)+mov(0)+mad(*SPECS[0])+output(1),
              mov(0)+mov(0)+mad(0,0,0,0)+output(0),
              mov(0)+mad(0,0,0,0)+output(1),mov(0)+mad(0,0,0,0,end=True)+output(0),
              mov(0)+mad(0,0,0,0),mov(0)+mad(0,0,0,0)+inst_words(0x01001e01,0x1c9caa00,0x0001c800,0x0001c800)):
        reject(lambda:bound(b))
    for n in range(len(code)):reject(lambda:bound(code[:n]))
    tex=mov(1,(0,1,0,1),15,True)+mov(2,(1,0,1,0),15,True)+mov(3,REP2,15,True)+mad(*OWNED)+output(3)
    assert bound(tex,True,0).evaluate((.25,.75,0.,1.))==(.1875,)*4
    reject(lambda:bound(tex,True,1))
    print("MAD 3840 register/mask +768 independent swizzle combinations +16384 random signed Q8 vectors +729 edge triples; exact fused/unfused rational oracle, 93 singleton mutations + liveness/domain/coord/trunc atomic PASS")

def fragment_refs(root,args,witness):
    make(root);actual=witness or [mad(*s) for s in SPECS]
    cases=[
        ("real_three_reg_y",mov(1)+mov(3,(0,2,2,3),3)+mov(0,(1,0,2,3),1)+actual[0]+output(1),False,0,lambda x,y:(x,x*y,0,1)),
        ("real_three_reg_w",mov(2)+mov(3,(1,0,2,3),1)+mov(0,IDENT,4)+actual[1]+output(2),False,0,lambda x,y:(x,y,0,x*y)),
        ("real_alias_w",mov(3,(0,1,2,0))+mov(1,(0,1,2,2),8)+actual[2]+output(3),False,0,lambda x,y:(x,y,0,x*y)),
        ("real_alias_xyz",mov(0,(0,1,2,0))+mov(1,REP2,7)+actual[3]+output(0),False,0,lambda x,y:(x*x,x*y,0,x)),
        ("owned_tex",mov(1,(0,1,0,1),15,True)+mov(2,(1,0,1,0),15,True)+mov(3,REP2,15,True)+mad(*OWNED)+output(3),True,0,lambda x,y:(x*y,)*4),
    ]
    for name,code,tex,coord,ref in cases:
        b=root/(name+".bind");m=root/(name+".bin");b.write_bytes(binding(tex,coord));m.write_bytes(bytes(256)+code)
        p=bind(b.read_bytes(),m.read_bytes());assert isinstance(p,MultiMadProgram)
        samples=[(x/8,y/8,0,1) for y in (1,3,5,7) for x in (1,3,5,7)]
        expected=bytes(quantum(v) for x,y,_,_ in samples for v in ref(x,y))
        got=bytes(quantum(v) for x,y,z,w in samples for v in p.evaluate((y,x,z,w) if tex else (x,y,z,w)))
        assert got==expected,(name,got.hex(),expected.hex())
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,m,worker=args[0],compiler=args[2],validator=args[3],cpu=True)
            assert rgba==expected;print(f"{name}: 16/16 exact GPU RGBA8 {diag.strip()}")
    return 80

def variants_glsl(op):
    active=tuple(i for i in range(4) if op.write_mask&(1<<i))
    sw=lambda j: "".join("xyzw"[i] for i in j)
    dst=f"r{op.dst}.{sw(active)}"
    a=f"r{op.a_reg}.{sw(tuple(op.a[i] for i in active))}"
    b=f"r{op.b_reg}.{sw(tuple(op.b[i] for i in active))}"
    c=f"r{op.c_reg}.{sw(tuple(op.c[i] for i in active))}"
    typ="float" if len(active)==1 else f"vec{len(active)}"
    return (op.glsl_statement(),f"{dst}=fma({a},{b},{c});",
            f"precise {typ} mul_result={a}*{b}; precise {typ} add_result=mul_result+{c}; {dst}=add_result;")

def raw_refs(root,args,witness):
    actual=witness or [mad(*s) for s in SPECS]
    variants=tuple((f"actual_{i}",raw,spec) for i,(raw,spec) in enumerate(zip(actual,SPECS)))+(
        ("owned_full",mad(*OWNED),OWNED),)
    header="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
 vec4 r0=uintBitsToFloat(operands[4*i]),r1=uintBitsToFloat(operands[4*i+1]),
      r2=uintBitsToFloat(operands[4*i+2]),r3=uintBitsToFloat(operands[4*i+3]);
 """
    if args:
        _,worker,cc,val=args
        operands=root/"operands.be32";operands.write_bytes(b"".join(pack_reg(r) for i in range(1026) for r in sample(i)))
        for reg in range(4):
            spv=build(header+f" values[i]=floatBitsToUint(r{reg});"+"\n}","comp",root,cc,val);out=root/f"identity-{reg}.be32"
            call([worker,spv,out,operands]);assert out.read_bytes()==b"".join(pack_reg(sample(i)[reg]) for i in range(1026))
        print("Independent input identity control: 16416/16416 uploaded raw binary32 words exact")
    count=0
    for label,raw,spec in variants:
        op=decode_mad_instruction(raw,end=False);assert spec_of(op)==spec
        expected=b"".join(pack_reg(oracle(sample(i),*spec)[op.dst]) for i in range(1026))
        assert b"".join(pack_reg(op.execute(sample(i))[op.dst]) for i in range(1026))==expected
        if args:
            _,worker,cc,val=args
            for mode,body in zip(("production","explicit_fma","precise_unfused"),variants_glsl(op)):
                text=header+body+f" values[i]=floatBitsToUint(r{op.dst});"+"\n}"
                spv=build(text,"comp",root,cc,val)
                # Inspect emitted SPIR-V opcodes to make sure explicit
                # FMA and precise non-contracted arithmetic are distinct.
                words=struct.unpack("<"+"I"*(spv.stat().st_size//4),spv.read_bytes())
                i=5;no_contract=set();mul=set();add=set();ext_imports=set();fma_sets=set()
                while i<len(words):
                    n=words[i]>>16;opcode=words[i]&65535;assert n and i+n<=len(words)
                    if opcode==11 and n>=3: # OpExtInstImport
                        name=struct.pack("<"+"I"*(n-2),*words[i+2:i+n]).split(bytes([0]),1)[0]
                        if name==b"GLSL.std.450":ext_imports.add(words[i+1])
                    if opcode==71 and n>=3 and words[i+2]==42:no_contract.add(words[i+1]) # Decoration NoContraction
                    if opcode==133:mul.add(words[i+2]) # OpFMul result ID
                    if opcode==129:add.add(words[i+2]) # OpFAdd result ID
                    if opcode==12 and n>=5 and words[i+4]==50:fma_sets.add(words[i+3]) # GLSL.std.450 Fma
                    i+=n
                fma=bool(ext_imports&fma_sets)
                if mode=="explicit_fma":assert fma,(label,mode)
                if mode=="precise_unfused":assert mul and add and (mul|add)<=no_contract and not fma,(label,mode)
                out=root/f"{label}-{mode}.be32";report,_=call([worker,spv,out,operands])
                assert out.read_bytes()==expected,(label,mode)
                print(f"{label} {mode}: 1026 x4 exact raw MAD binary32 words Vulkan {report.decode().strip()}")
                count+=1026*4
        else:count+=1026*4
    return count

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=4,metavar=("FRAGMENT_WORKER","RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    witness=orig(p.elf) if p.elf else None;cpu_controls()
    with tempfile.TemporaryDirectory() as d:
        counts=fragment_refs(Path(d),p.vulkan,witness),raw_refs(Path(d),p.vulkan,witness)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print(f"MAD {counts[0]} reference RGBA8 pixels; {counts[1]} exact selected raw IEEE words"+(" (production/Fma/precise noncontracted separately)" if p.vulkan else "")+"; "+("original source and four MAD rows untouched; " if witness else "owned fixture; ")+"not whole original shader/game")
if __name__=="__main__":main()
