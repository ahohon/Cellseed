"""Actual contiguous static4 MAD/FRC window and dependent consumed-domain proof."""
import argparse
import hashlib
from itertools import product
from pathlib import Path
import random
import struct
import tempfile
from fixtures import make,inst_words
from fp import bind,decode_mad_instruction,decode_register_frc_instruction,execute_mad_frc_window,MixedMadFrcProgram,Unsupported
from replay import execute,call,build
from test_max import mov,output,binding,bitbank,quantum
from test_flr import sample,pack_reg
from test_mad import mad,spec_of,oracle as mad_oracle
from test_frc_pair import frc,oracle as frc_oracle

IDENT=(0,1,2,3); REP0=(0,)*4; REP1=(1,)*4
ELF_SHA="cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7"
SHAS=("f9fc48b5551530bd322b0e504ce53af58cbf52551be66d1bc5e6a944d0d1bed5",
      "a8d49880a45b06a71ad6e951de1b1b3cf641f295e864763d59499228c6c39330")
ACTUAL=((3,3,3,1,REP1,IDENT,IDENT,8),(0,0,IDENT,1))
DEPENDENT=((2,1,1,1,REP0,REP1,(2,)*4,1),(3,2,REP0,2))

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
        if pos in (0x48a0,0x48b0):found[pos]=(insns,literals,buf)
        pos+=16;insns+=1
        if not ins[2]&0x80000000 and any(u&3==2 for u in ins[1:]):pos+=16;literals+=1
        if ins[0]&1:break
    assert (pos,insns,literals)==(len(raw),1150,437) and ins[0]&1 and found.keys()=={0x48a0,0x48b0}
    assert found[0x48a0][:2]==(841,321) and found[0x48b0][:2]==(842,321)
    rows=tuple(found[p][2] for p in (0x48a0,0x48b0));assert tuple(hashlib.sha256(r).hexdigest() for r in rows)==SHAS
    m,f=decode_mad_instruction(rows[0],end=False),decode_register_frc_instruction(rows[1],end=False)
    assert spec_of(m)==ACTUAL[0] and (f.dst,f.src_reg,f.lanes,f.write_mask)==ACTUAL[1]
    print(f"Original static4 adjacent MAD +0x48a0 instruction841, FRC +0x48b0 instruction842, 321 prior literal slots; untouched SHA {SHAS[0]} {SHAS[1]}")
    return rows

def rows(spec):return mad(*spec[0]),frc(*spec[1])
def ops(spec):a,b=rows(spec);return decode_mad_instruction(a,end=False),decode_register_frc_instruction(b,end=False)
def reject(fn,reason=None):
    try:fn()
    except Unsupported as e:
        if reason is not None:assert reason in str(e),str(e)
        return
    raise AssertionError("invalid MAD/FRC window accepted")
def expected(bank,spec):
    first=mad_oracle(bank,*spec[0]);dst,src,lanes,mask=spec[1]
    for j in range(4):
        if mask&(1<<j):
            v=first[src][lanes[j]]
            if abs(v)>2 or v*256!=int(v*256):return first,None
    return first,frc_oracle(first,*spec[1])
def bound(code,tex=False,coord=0):return bind(binding(tex,coord),bytes(256)+code)
def dependent_code(tex=False,good=True):
    return mov(1,(0,3,2,1) if good else IDENT,7,tex)+mov(3,IDENT,13,tex)+b"".join(rows(DEPENDENT))+output(3)
def cpu_controls():
    rng=random.Random(8004);accepted=rejected=0
    for _ in range(16384):
        bank=sample(rng.randrange(1026))
        m=(*[rng.randrange(4) for i in range(4)],*[tuple(rng.randrange(4) for _ in range(4)) for i in range(3)],rng.randrange(1,16))
        f=(rng.randrange(4),rng.randrange(4),tuple(rng.randrange(4) for _ in range(4)),rng.randrange(1,16))
        spec=(m,f);first,second=expected(bank,spec);instructions=ops(spec);before=bitbank(bank)
        if second is None:
            reject(lambda:execute_mad_frc_window(bank,*instructions),"consumed MAD result outside bounded FRC Q8 domain")
            rejected+=1
        else:
            assert tuple(bitbank(v) for v in execute_mad_frc_window(bank,*instructions))==(bitbank(first),bitbank(second));accepted+=1
        assert bitbank(bank)==before
    assert accepted+rejected==16384 and accepted and rejected
    # True dependency consumes lane R2.x created by row one; no prior temp
    # exists. Only the exact Q8 in range subset is legal.
    good=bound(dependent_code())
    first,second=good.evaluate_intermediates((-.25,.25,0.,1.))
    assert first[2]==(-.25,None,None,None) and first[3]==(-.25,None,0.,1.)
    assert second[3]==(-.25,.75,0.,1.)
    bad=bound(dependent_code(good=False))
    for varying,reason in (((1/256,1/256,0.,1.),"consumed MAD result outside bounded FRC Q8 domain"),
                           ((2.,2.,2.,1.),"consumed MAD result outside bounded FRC Q8 domain"),
                           ((.1,1.,0.,1.),"MAD requires defined signed exact Q8"),
                           ((-.0,1.,0.,1.),"MAD requires defined signed exact Q8")):
        reject(lambda:bad.evaluate_intermediates(varying),reason)
    assert bad.evaluate((-.25,1.,0.,1.))==(-.25,.75,0.,1.)
    # Unconsumed exact wide/Q16 results are preserved, not rejected or
    # rounded merely because FRC has a narrower domain.
    a=ops(ACTUAL)
    for x,y,z,value in ((2.,2.,2.,6.),(1/256,1/256,0.,1/65536)):
        bank=((-.25,0.,0.,1.),(0.,0.,0.,z),(0.,)*4,(0.,x,0.,y))
        before=bitbank(bank);first,second=execute_mad_frc_window(bank,*a)
        assert first[3][3]==second[3][3]==value and second[0][0]==.75 and bitbank(bank)==before
    # Each nonterminal row and export separately constrained.
    m,f=rows(DEPENDENT)
    for code in (mov(1,IDENT,1)+mov(3,IDENT,13)+m+f+output(3),
                 mov(1)+mov(3,IDENT,13)+mad(2,1,1,1,mask=2)+f+output(3),
                 mov(1)+m+f+output(3),
                 mov(1)+mov(3,tex=True)+m+f+output(3),
                 mov(1)+mov(1)+m+f+output(3),
                 mov(1)+mov(3)+m+f+output(2),
                 mov(1)+mov(3)+mad(*DEPENDENT[0],end=True)+f+output(3),
                 mov(1)+mov(3)+m+frc(*DEPENDENT[1],end=True)+output(3),
                 mov(1)+mov(3)+m+f, mov(1)+mov(3)+m+f+f+output(3),
                 mov(1)+mov(3)+m+f+inst_words(0x01001e01,0x1c9caa00,0x0001c800,0x0001c800)):
        reject(lambda:bound(code))
    code=dependent_code()
    for n in range(len(code)):reject(lambda:bound(code[:n]))
    tex=dependent_code(True)
    assert bound(tex,True,0).evaluate((.25,.75,0.,1.))==(.25,.25,0.,1.)
    reject(lambda:bound(tex,True,1))
    print(f"MAD/FRC 16384 random full-bank sequences ({accepted} admitted, {rejected} dependent Q16/range refusals), explicit Q16/range/domain and untouched-wide controls, dependency/liveness/coord/trunc atomic PASS")

def fragment_refs(root,args,witness):
    make(root);actual=witness or rows(ACTUAL)
    cases=[
        ("real_window",mov(0)+mov(3,(0,1,2,0))+mov(1,(0,1,2,2),8)+b"".join(actual)+output(0),False,0,lambda x,y:(x,y,0,1)),
        ("real_visible_frac",mov(0,(3,1,2,0))+mov(3,(0,1,2,0))+mov(1,(0,1,2,2),8)+b"".join(actual)+output(0),False,0,lambda x,y:(0,y,0,x)),
        ("owned_dependency",dependent_code(),False,0,lambda x,y:(x,x,0,1)),
        ("owned_tex_dependency",dependent_code(True),True,0,lambda x,y:(y,y,0,1)),
    ]
    for name,code,tex,coord,ref in cases:
        b=root/(name+".bind");m=root/(name+".bin");b.write_bytes(binding(tex,coord));m.write_bytes(bytes(256)+code)
        p=bind(b.read_bytes(),m.read_bytes());assert isinstance(p,MixedMadFrcProgram)
        samples=[(x/8,y/8,0,1) for y in (1,3,5,7) for x in (1,3,5,7)]
        golden=bytes(quantum(v) for x,y,_,_ in samples for v in ref(x,y))
        # Preflight every exact fixture sample through the dependent-domain
        # CPU checks before emitting/rendering its diagnostic GLSL.
        got=bytes(quantum(v) for x,y,z,w in samples for v in p.evaluate((y,x,z,w) if tex else (x,y,z,w)))
        assert got==golden,(name,got.hex(),golden.hex())
        if args:
            rgba,_,diag=execute(root/"vp.bin",b,m,worker=args[0],compiler=args[2],validator=args[3],cpu=True)
            assert rgba==golden;print(f"{name}: 16/16 exact GPU RGBA8 {diag.strip()}")
    return 64

def sample_window(i,dependent):
    bank=sample(i)
    if dependent:
        b=list(bank);x=b[1][0];b[1]=(x,1. if i%2 else -1.,0.,b[1][3])
        return tuple(b)
    if i==1025:return ((-.25,0.,0.,1.),(0.,0.,0.,2.),(0.,)*4,(0.,2.,0.,2.))
    return bank

def raw_refs(root,args,witness):
    variants=(("actual",witness or rows(ACTUAL),ACTUAL,False),
              ("owned_dependent",rows(DEPENDENT),DEPENDENT,True))
    header="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
 vec4 r0=uintBitsToFloat(operands[4*i]),r1=uintBitsToFloat(operands[4*i+1]),
      r2=uintBitsToFloat(operands[4*i+2]),r3=uintBitsToFloat(operands[4*i+3]);
 """
    count=0;identities=0
    for label,raw,spec,dep in variants:
        instructions=(decode_mad_instruction(raw[0],end=False),decode_register_frc_instruction(raw[1],end=False))
        m,f=instructions;assert spec_of(m)==spec[0] and (f.dst,f.src_reg,f.lanes,f.write_mask)==spec[1]
        banks=[sample_window(i,dep) for i in range(1026)]
        # Every operand bank is independently preflighted and compared
        # before any GPU dispatch; invalid consumed domains never get GPU
        # reference results in this diagnostic.
        expect=[];cpu=[]
        for bank in banks:
            first,second=expected(bank,spec);assert second is not None
            a,b=execute_mad_frc_window(bank,*instructions)
            assert (bitbank(a),bitbank(b))==(bitbank(first),bitbank(second))
            expect.append((first,second));cpu.append((a,b))
        if not dep:assert expect[-1][1][3][3]==6.
        if args:
            _,worker,cc,val=args
            operands=root/(label+"-operands.be32")
            operands.write_bytes(b"".join(pack_reg(r) for bank in banks for r in bank))
            for reg in range(4):
                spv=build(header+f" values[i]=floatBitsToUint(r{reg});"+"\n}","comp",root,cc,val);out=root/f"{label}-identity-{reg}.be32"
                call([worker,spv,out,operands]);assert out.read_bytes()==b"".join(pack_reg(bank[reg]) for bank in banks)
                identities+=1026*4
            print(f"{label}: 16416/16416 independently uploaded identity operand words exact")
        for step,reg in product(range(2),range(4)):
            golden=b"".join(pack_reg(v[step][reg]) for v in expect)
            assert b"".join(pack_reg(v[step][reg]) for v in cpu)==golden
            if args:
                _,worker,cc,val=args
                text=header+"".join(op.glsl_statement() for op in instructions[:step+1])+f" values[i]=floatBitsToUint(r{reg});"+"\n}"
                spv=build(text,"comp",root,cc,val);out=root/f"{label}-{step}-{reg}.be32"
                call([worker,spv,out,operands]);assert out.read_bytes()==golden,(label,step,reg)
            count+=1026*4
        print(f"{label}: both intermediate full banks (2 steps x4 regs x1026 x4) exact"+(" Vulkan" if args else " CPU"))
    return count,identities

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=4,metavar=("FRAGMENT_WORKER","RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    witness=orig(p.elf) if p.elf else None;cpu_controls()
    with tempfile.TemporaryDirectory() as d:
        counts=fragment_refs(Path(d),p.vulkan,witness),raw_refs(Path(d),p.vulkan,witness)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print(f"MAD/FRC {counts[0]} reference RGBA8 pixels; {counts[1][0]} exact full-bank intermediate IEEE words, {counts[1][1]} uploaded identity words; "+("two contiguous original rows untouched; " if witness else "owned fixture; ")+"not whole original shader/game")
if __name__=="__main__":main()
