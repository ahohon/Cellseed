"""Actual static4 natural prefix: literal MOV, literal MAD, TEX0 literal MUL, then explicit SIN stop."""
import argparse
import hashlib
from fractions import Fraction
from itertools import product
from pathlib import Path
import struct
import tempfile
from fixtures import inst_words
from fp import Unsupported,_instruction
from natural_prefix import decode_natural_prefix
from replay import call,build

ELF_SHA="cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7"
PREFIX_SHA="fe79f94a68cbe9de94496e70d1e550d0d32b6480a1e8fc08523e683d2ef5c7e2"
SLOT_SHAS=(
 "bea9923ba40b7b16744138ff00bf61d59a53fc71337438765ab27b9ee24330b5",
 "2e585b4c85e2387cfb9c25028a061c6ba2aa3749f82453ffd895b5aaa393d8e4",
 "2c1dc2802a8fa24e89c844c9311f5d0adf7414b181f9ec0c22846b2b3b4cea7a",
 "3a1446a763120427420fa4de68cc1f31043d6c38202f26e8e747f485cacb2814",
 "e65b125aa8aa099f29743b88580674c02c47271f50cb24f5780a73a3fb39326d",
 "ad3f538eed76ec2ce74afa1b04f4dba15ffe18b32176492bbd6d18d82ca87e93",
 "94b5f200798e07f8db4b4ae143dd0facabdec0de9aa0ab7c82d2477af5a1657b",
)
ACTUAL_CONSTANTS=(2.,.5,30.,720.,480.)
MARK=0x5EEDCAFE
NONE=(None,)*4
def bits(v):return struct.unpack(">I",struct.pack(">f",v))[0]
def literal(*vals):
    return inst_words(*(bits(v) for v in vals),*(0 for _ in range(4-len(vals))))
def owned_prefix(values=ACTUAL_CONSTANTS):
    # Authored canonical instruction fixture for public tests without external ELF.
    a,b,c,w,h=values
    return (inst_words(0x01000200,0x1c9c0002,0x0001c800,0x0001c800)+literal(a)
            +inst_words(0x04000800,0x1c9c0000,0x00000002,0x0000aa02)+literal(b,c)
            +inst_words(0x02008600,0x1c9dc801,0x00000802,0x3fe1c800)+literal(w,h)
            +inst_words(0x23000800,0x1c9d5400,0x0001c800,0x0001c800))

def original(elf):
    blob=elf.read_bytes();assert hashlib.sha256(blob).hexdigest()==ELF_SHA
    fpo=blob[0x20524:0x269b4]
    assert hashlib.sha256(fpo).hexdigest()=="e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd"
    assert struct.unpack_from(">8I",fpo)==(0x1b5c,6,0x6490,4,0x20,0x140,0x6330,0x160)
    raw=fpo[0x160:0x6490];assert hashlib.sha256(raw).hexdigest()=="3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee"
    assert hashlib.sha256(raw[:112]).hexdigest()==PREFIX_SHA
    assert tuple(hashlib.sha256(raw[p:p+16]).hexdigest() for p in range(0,112,16))==SLOT_SHAS
    pos=insns=literals=0;prefix=[]
    while pos<len(raw):
        assert len(raw)-pos>=16
        ins=_instruction(raw[pos:pos+16])
        if insns<4:prefix.append((pos,(ins[0]>>24)&63,literals))
        pos+=16;insns+=1
        if not ins[2]&0x80000000 and any(u&3==2 for u in ins[1:]):pos+=16;literals+=1
        if ins[0]&1:break
    assert (pos,insns,literals)==(len(raw),1150,437) and ins[0]&1
    assert prefix==[(0,1,0),(0x20,4,1),(0x40,2,2),(0x60,0x23,3)]
    print("Original static4 natural prefix verified: MOV +0, MAD +0x20, MUL +0x40 with three actual immutable literal slots; first unsupported SIN +0x60; prefix SHA",PREFIX_SHA)
    return raw

def reject(fn):
    try:fn()
    except Unsupported:return
    raise AssertionError("invalid natural prefix accepted")

def oracle(uv,constants):
    a,b,c,w,h=map(Fraction,constants);u,v=map(Fraction,uv)
    x=float(a);z=float(a*b+c);xx=float(u*w);yy=float(v*h)
    # Independent rational proof of binary32 exactness for every defined word.
    for exact,value in ((a,x),(a*b+c,z),(u*w,xx),(v*h,yy)):
        packed=struct.unpack(">f",struct.pack(">f",value))[0]
        assert Fraction(packed)==exact
    return (((x,None,None,None),NONE,NONE,NONE),
            ((x,None,z,None),NONE,NONE,NONE),
            ((xx,yy,z,None),NONE,NONE,NONE))

def verify(obs,uv,constants):
    assert (obs.retired,obs.stop_offset,obs.stop_opcode,obs.stop_reason)==(3,0x60,0x23,"unsupported SIN")
    assert tuple(s.bank for s in obs.steps)==oracle(uv,constants)
    assert [(s.offset,s.next_offset,s.opcode,s.defined_masks) for s in obs.steps]==[
        (0,0x20,1,(1,0,0,0)),(0x20,0x40,4,(5,0,0,0)),(0x40,0x60,2,(7,0,0,0))]
    assert all(s.bank[0][3] is None and s.bank[1:]==(NONE,NONE,NONE) for s in obs.steps)

def cpu_controls(raw):
    profile=decode_natural_prefix(raw)
    for i,j in product(range(257),repeat=2):
        uv=(i/256,j/256);verify(profile.execute(uv),uv,ACTUAL_CONSTANTS)
    count=0
    # Mutations in 4 instruction fields are all refused; literal data
    # follows explicit arithmetic domain, not hardcoded output values.
    base=raw[:112]
    for off,byte,bit in product((0,0x20,0x40,0x60),range(16),range(8)):
        mutation=bytearray(base);mutation[off+byte]^=1<<bit
        reject(lambda:decode_natural_prefix(mutation));count+=1
    assert count==512
    for n in range(112):reject(lambda:decode_natural_prefix(base[:n]))
    reject(lambda:decode_natural_prefix(base+bytes(65537-len(base))))
    for bad in (None,float('nan'),float('inf'),-float('inf'),2**-149,1/65536,.1,-1/256,257/256,-0.0):
        for lane in (0,1):
            values=[.5,.5];values[lane]=bad
            reject(lambda:profile.execute(values))
    reject(lambda:profile.execute((0.,)));reject(lambda:profile.execute((0.,.5,1.)))
    changed=(-1.5,.75,-15.25,640.,360.)
    altered=decode_natural_prefix(owned_prefix(changed))
    for uv in ((0.,0.),(.25,.75),(1.,1.)):
        verify(altered.execute(uv),uv,changed)
    assert altered.execute((.25,.75)).steps[-1].bank[0]==(160.,270.,-16.375,None)
    # Boundary cases prove finite exact domain not a patch of actual constants.
    for values in ((-2.,2.,32.,1024.,0.),(2.,2.,-32.,0.,1024.),(2.,2.,32.,1024.,1024.)):
        p=decode_natural_prefix(owned_prefix(values));verify(p.execute((1.,1.)),(1.,1.),values)
    for index in range(5):
        common=(float('nan'),float('inf'),-float('inf'),-0.0,1/65536,.1)
        extra=((2.00390625,-2.00390625) if index<2 else (32.00390625,-32.00390625) if index==2 else (1025.,-1.,1.5))
        for value in common+extra:
            vals=list(ACTUAL_CONSTANTS);vals[index]=value
            reject(lambda:decode_natural_prefix(owned_prefix(vals)))
    for offset,used in ((0x10,1),(0x30,2),(0x50,2)):
        for lane in range(used,4):
            mutation=bytearray(base);mutation[offset+lane*4:offset+(lane+1)*4]=inst_words(bits(1.0))
            reject(lambda:decode_natural_prefix(mutation))
    print("Natural prefix 66049 exhaustive TEX0.xy Q8 inputs, 512 forbidden instruction mutations, 112 truncations, literal/input domain controls and independently changed valid literals PASS")

def samples():
    yield (0.,0.);yield (1.,1.);yield (1.,0.);yield (0.,1.)
    for i in range(1022):yield ((i%257)/256,((i*73)%257)/256)

def marker_words(bank,reg):
    return tuple(MARK if v is None else bits(v) for v in bank[reg])

def raw_refs(root,args,raw):
    p=decode_natural_prefix(raw);uvs=list(samples());assert len(uvs)==1026
    expect=[]
    for uv in uvs:
        o=p.execute(uv);verify(o,uv,ACTUAL_CONSTANTS);expect.append(oracle(uv,ACTUAL_CONSTANTS))
    if args:
        worker,cc,val=args
        # Independently supplied TEX0.xy only. Other raw words are
        # diagnostic storage padding and never read as guest inputs.
        operands=root/"tex-operands.be32"
        operands.write_bytes(b"".join(struct.pack(">16I",bits(u),bits(v),*(MARK for _ in range(14))) for u,v in uvs))
        header="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
 vec2 tex_xy=uintBitsToFloat(operands[4*i].xy);
 """
        identity=header+f" uvec4 marker=uvec4({MARK}u); marker.xy=floatBitsToUint(tex_xy); values[i]=marker; }}"
        spv=build(identity,"comp",root,cc,val);out=root/"identity.be32"
        call([worker,spv,out,operands]);assert out.read_bytes()==b"".join(struct.pack(">4I",bits(u),bits(v),MARK,MARK) for u,v in uvs)
        print("Independent TEX0.xy upload identity: 2052/2052 actual input words exact, 2052 separate diagnostic markers unchanged")
    defined=undefined=0
    swizzles=("x","xz","xyz")
    for step,reg in product(range(1,4),range(4)):
        words=[marker_words(v[step-1],reg) for v in expect]
        # Defined counters are semantic words, markers are separate
        # diagnostic words; no claim that uninitialized registers have values.
        defined+=sum(v is not None for bank in expect for v in bank[step-1][reg])
        undefined+=sum(v is None for bank in expect for v in bank[step-1][reg])
        wanted=b"".join(struct.pack(">4I",*w) for w in words)
        if args:
            # r0 itself remains uninitialized except for true writes.
            # Undefined lanes are never read from it; a distinct uvec4
            # diagnostic marker buffer represents non-observed lanes.
            text=header+" vec4 r0;"+p.glsl_statements(step)+f" uvec4 marker=uvec4({MARK}u);"
            if reg==0:
                sw=swizzles[step-1];text+=f"marker.{sw}=floatBitsToUint(r0.{sw});"
            text+=" values[i]=marker; }"
            spv=build(text,"comp",root,cc,val);out=root/f"step{step}-reg{reg}.be32"
            call([worker,spv,out,operands]);assert out.read_bytes()==wanted,(step,reg)
    assert (defined,undefined)==(6156,43092)
    print(f"Natural prefix {'Vulkan' if args else 'CPU'} 3 steps x4 observed regs x1026 x4: {defined} semantically defined words exact; {undefined} separate undefined-lane diagnostic marker words unchanged")
    return defined,undefined

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=3,metavar=("RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    raw=original(p.elf) if p.elf else owned_prefix();cpu_controls(raw)
    with tempfile.TemporaryDirectory() as d:
        counts=raw_refs(Path(d),p.vulkan,raw)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print("Natural 3 actual-shaped instructions completed, partial R0 masks 1/5/7, explicit unsupported original SIN at +0x60; no full shader or frame")
if __name__=="__main__":main()
