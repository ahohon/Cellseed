"""Two contiguous genuine static4 FRC rows: partial-register liveness and raw intermediate proof."""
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
from fp import bind,decode_register_frc_instruction,TwoFrcProgram,Unsupported
from replay import execute,call,build
from test_max import mov,output,binding,bitbank,quantum
from test_flr import sample,pack_reg

IDENT=(0,1,2,3)
ELF_SHA="cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7"
WINDOWS=(
 (0x5720,1006,388,"36000e08b084a9f9d633ed33bc6f04507c9b426b8a6758cd752f1306b201a4ad","a8d49880a45b06a71ad6e951de1b1b3cf641f295e864763d59499228c6c39330"),
 (0x58d0,1027,394,"a8d49880a45b06a71ad6e951de1b1b3cf641f295e864763d59499228c6c39330","8ab749edf0209ade26964e1b3b526d389183ff31ba811f1b74d9e08a29401476"),
 (0x2b80,509,187,"8b59b15f81a62c5b08ae39748b1fbd5c288258d038ba3cb5fe1af20c1814d7df","63e924be26896e774581772b4f9449bb82910259bbfe4bcf5a7ecc9dafb3c9aa"),
)
SPECS=(((0,0,IDENT,8),(0,0,IDENT,1)),
       ((0,0,IDENT,1),(2,0,(2,2,2,2),8)),
       ((3,3,IDENT,1),(2,3,IDENT,8)))
DEPENDENT=((2,1,(3,3,3,3),1),(3,2,(0,0,0,0),2))

def orig(elf):
    blob=elf.read_bytes();assert hashlib.sha256(blob).hexdigest()==ELF_SHA
    fpo=blob[0x20524:0x269b4]
    assert hashlib.sha256(fpo).hexdigest()=="e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd"
    assert struct.unpack_from(">8I",fpo)==(0x1b5c,6,0x6490,4,0x20,0x140,0x6330,0x160)
    raw=fpo[0x160:0x6490];assert hashlib.sha256(raw).hexdigest()=="3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee"
    pos=insns=literals=0;found={};wanted={w[0]+j*16 for w in WINDOWS for j in range(2)}
    while pos<len(raw):
        assert len(raw)-pos>=16
        buf=raw[pos:pos+16];ins=tuple((u>>16)|((u&65535)<<16) for u in struct.unpack(">4I",buf))
        if pos in wanted:found[pos]=(insns,literals,buf)
        pos+=16;insns+=1
        if not ins[2]&0x80000000 and any(u&3==2 for u in ins[1:]):pos+=16;literals+=1
        if ins[0]&1:break
    assert (pos,insns,literals)==(len(raw),1150,437) and ins[0]&1 and found.keys()==wanted
    pairs=[]
    for (offset,index,lits,sha0,sha1),specs in zip(WINDOWS,SPECS):
        first,second=found[offset],found[offset+16]
        assert first[:2]==(index,lits) and second[:2]==(index+1,lits)
        rows=(first[2],second[2])
        assert tuple(hashlib.sha256(r).hexdigest() for r in rows)==(sha0,sha1)
        for r,spec in zip(rows,specs):
            op=decode_register_frc_instruction(r,end=False)
            assert (op.dst,op.src_reg,op.lanes,op.write_mask)==spec
        print(f"Original static4 contiguous FRC +0x{offset:x}/+0x{offset+16:x}, instructions{index}/{index+1}, same {lits} prior literal slots; untouched words SHA {sha0} {sha1}")
        pairs.append(rows)
    return pairs

def frc(dst,src,lanes=IDENT,mask=15,end=False):
    return inst_words(0x10000000|(mask<<9)|(dst<<1)|int(end),0x1c9c0000|swizzle_operand(lanes)|(src<<2),0x0001c800,0x0001c800)
def reject(fn):
    try:fn()
    except Unsupported:return
    raise AssertionError("invalid FRC window accepted")
def frac(v):
    q=Fraction(v)
    return float(q-math.floor(q))
def oracle(bank,dst,src,lanes,mask):
    return tuple(tuple(frac(bank[src][lanes[j]]) if i==dst and mask&(1<<j) else bank[i][j]
                       for j in range(4)) for i in range(4))
def chain(bank,specs):
    a=oracle(bank,*specs[0]);return a,oracle(a,*specs[1])
def bound(code,tex=False,coord=0):return bind(binding(tex,coord),bytes(256)+code)
def cpu_controls():
    bank=sample(299);count=0
    for dst,src,mask,lanes in product(range(4),range(4),range(1,16),product(range(4),repeat=4)):
        spec=(dst,src,lanes,mask);op=decode_register_frc_instruction(frc(*spec),end=False)
        assert (op.dst,op.src_reg,op.lanes,op.write_mask)==spec
        assert bitbank(op.execute(bank))==bitbank(oracle(bank,*spec));count+=1
    assert count==61440
    rng=random.Random(7810)
    for _ in range(16384):
        bank=sample(rng.randrange(1026))
        specs=tuple((rng.randrange(4),rng.randrange(4),tuple(rng.randrange(4) for _ in range(4)),rng.randrange(1,16)) for i in range(2))
        ops=tuple(decode_register_frc_instruction(frc(*spec),end=False) for spec in specs)
        first=ops[0].execute(bank);second=ops[1].execute(first);expected=chain(bank,specs)
        assert tuple(bitbank(v) for v in (first,second))==tuple(bitbank(v) for v in expected)
    op=decode_register_frc_instruction(frc(0,1,mask=1),end=False)
    for bad in (None,float('nan'),float('inf'),-float('inf'),2**-149,0.1,1e300,2.00390625,-2.00390625):
        b=[[1.]*4,[bad,0.,0.,0.],[0.]*4,[0.]*4]
        reject(lambda:op.execute(b));assert b[0]==[1.]*4 and b[1][0] is bad
    original=[0x10000200,0x1c9dc804,0x0001c800,0x0001c800];valid=invalid=0
    for i,bit in product(range(4),range(32)):
        c=original.copy();c[i]^=1<<bit
        legal=(i==0 and bit in (1,2,10,11,12)) or (i==1 and (bit in (2,3) or 9<=bit<=16))
        if legal:decode_register_frc_instruction(inst_words(*c),end=False);valid+=1
        else:reject(lambda:decode_register_frc_instruction(inst_words(*c),end=False));invalid+=1
    assert (valid,invalid)==(15,113)
    code=mov(1,(0,1,2,0),8)+mov(3,IDENT,13)+frc(*DEPENDENT[0])+frc(*DEPENDENT[1])+output(3)
    p=bound(code);intermediate,final=p.evaluate_intermediates((-.25,.25,0.,1.))
    assert intermediate[2]==(.75,None,None,None) and intermediate[3]==(-.25,None,0.,1.)
    assert final[2]==intermediate[2] and final[3]==(-.25,.75,0.,1.)
    assert p.evaluate((-.25,.25,0.,1.))==final[3]
    for b in (mov(1,IDENT,1)+mov(3,IDENT,13)+frc(*DEPENDENT[0])+frc(*DEPENDENT[1])+output(3),
              mov(1)+mov(3,IDENT,13)+frc(2,1,mask=2)+frc(*DEPENDENT[1])+output(3),
              mov(1)+frc(*DEPENDENT[0])+frc(*DEPENDENT[1])+output(3),
              mov(0)+mov(1,tex=True)+frc(0,0)+frc(1,0)+output(1),
              mov(0)+mov(0)+frc(0,0)+frc(0,0)+output(0),
              mov(0)+frc(0,0)+frc(0,0)+output(1),
              mov(0)+frc(0,0)+frc(0,0,end=True)+output(0),
              mov(0)+frc(0,0)+output(0),
              mov(0)+frc(0,0)+frc(0,0)+frc(0,0)+output(0),
              mov(0)+frc(0,0)+frc(0,0)+inst_words(0x01001e01,0x1c9caa00,0x0001c800,0x0001c800)):
        reject(lambda:bound(b))
    for n in range(len(code)):reject(lambda:bound(code[:n]))
    tex=mov(1,(0,1,0,1),3,True)+frc(2,1,(0,1,0,1))+frc(2,2)+output(2)
    assert bound(tex,True,1).evaluate((.25,.75,99,99))==(.25,.75,.25,.75)
    reject(lambda:bound(tex,True,0))
    print("FRC pair 61440 exhaustive opcode register/mask/swizzles +16384 random two-op signed Q8 sequences; 113 singleton mutations + dependent liveness/domain/coord/trunc atomic PASS")

def fragment_refs(root,args,witness):
    make(root);actual=witness or [tuple(frc(*s) for s in pair) for pair in SPECS]
    cases=[
        ("real_same",mov(0)+b"".join(actual[0])+output(0),False,0,lambda x,y:(x,y,0,0)),
        ("real_cross_0",mov(0,(0,1,1,3))+mov(2,IDENT,7)+b"".join(actual[1])+output(2),False,0,lambda x,y:(x,y,0,y)),
        ("real_cross_3",mov(3,(0,1,2,0))+mov(2,IDENT,7)+b"".join(actual[2])+output(2),False,0,lambda x,y:(x,y,0,x)),
        ("owned_dependent",mov(1,(0,1,2,0),8)+mov(3,IDENT,13)+frc(*DEPENDENT[0])+frc(*DEPENDENT[1])+output(3),False,0,lambda x,y:(x,x,0,1)),
        ("owned_tex",mov(1,(0,1,0,1),3,True)+frc(2,1,(0,1,0,1))+frc(2,2)+output(2),True,1,lambda x,y:(y,x,y,x)),
    ]
    for name,code,tex,coord,ref in cases:
        b=root/(name+".bind");m=root/(name+".bin");b.write_bytes(binding(tex,coord));m.write_bytes(bytes(256)+code)
        p=bind(b.read_bytes(),m.read_bytes());assert isinstance(p,TwoFrcProgram)
        samples=[(x/8,y/8,0,1) for y in (1,3,5,7) for x in (1,3,5,7)]
        expected=bytes(quantum(v) for x,y,_,_ in samples for v in ref(x,y))
        got=bytes(quantum(v) for x,y,z,w in samples for v in p.evaluate((y,x,z,w) if tex else (x,y,z,w)))
        assert got==expected,(name,got.hex(),expected.hex())
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,m,worker=args[0],compiler=args[2],validator=args[3],cpu=True)
            assert rgba==expected;print(f"{name}: 16/16 exact GPU RGBA8 {diag.strip()}")
    return 80

def raw_refs(root,args,witness):
    actual=witness or [tuple(frc(*s) for s in pair) for pair in SPECS]
    variants=tuple((f"actual_{i}",rows,specs) for i,(rows,specs) in enumerate(zip(actual,SPECS)))+(
        ("dependent",tuple(frc(*s) for s in DEPENDENT),DEPENDENT),)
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
    for label,rows,specs in variants:
        ops=tuple(decode_register_frc_instruction(r,end=False) for r in rows)
        for op,spec in zip(ops,specs):assert (op.dst,op.src_reg,op.lanes,op.write_mask)==spec
        expect=[];cpu=[]
        for i in range(1026):
            bank=sample(i);expected=chain(bank,specs)
            first=ops[0].execute(bank);second=ops[1].execute(first)
            assert tuple(bitbank(v) for v in (first,second))==tuple(bitbank(v) for v in expected)
            expect.append(expected);cpu.append((first,second))
        for step,reg in product(range(2),range(4)):
            expected=b"".join(pack_reg(v[step][reg]) for v in expect)
            assert b"".join(pack_reg(v[step][reg]) for v in cpu)==expected
            if args:
                _,worker,cc,val=args
                text=header+"".join(op.glsl_statement() for op in ops[:step+1])+f" values[i]=floatBitsToUint(r{reg});"+"\n}"
                spv=build(text,"comp",root,cc,val);out=root/f"{label}-{step}-{reg}.be32"
                report,_=call([worker,spv,out,operands]);assert out.read_bytes()==expected,(label,step,reg)
            count+=1026*4
        print(f"{label}: both intermediate full banks (2 steps x4 regs x1026 x4) exact"+(" Vulkan" if args else " CPU"))
    return count

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=4,metavar=("FRAGMENT_WORKER","RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    witness=orig(p.elf) if p.elf else None;cpu_controls()
    with tempfile.TemporaryDirectory() as d:
        counts=fragment_refs(Path(d),p.vulkan,witness),raw_refs(Path(d),p.vulkan,witness)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print(f"FRC pair {counts[0]} reference RGBA8 pixels; {counts[1]} exact full-bank intermediate IEEE words; "+("original source and six contiguous FRC rows untouched; " if witness else "owned fixture; ")+"not whole original shader/game")
if __name__=="__main__":main()
