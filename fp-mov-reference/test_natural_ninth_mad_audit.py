"""Exact independent fused/separate counterexample for actual ninth MAD."""
import argparse
from fractions import Fraction
import hashlib
from itertools import product
from pathlib import Path
import struct
import tempfile
from fixtures import inst_words
from fp import Unsupported
from natural_sin_prefix import TAINT
from natural_tainted_add import decode_tainted_add_prefix
from natural_ninth_mad_audit import decode_ninth_mad_audit,ninth_mad_models,DIVERGENCE
from test_agreement_mad_prefix import original,reference_models,ref_round,val
from test_natural_tainted_add import owned_fixture
from test_experimental_sin_prefix import reject
from test_natural_prefix import ELF_SHA,MARK,bits
from replay import call,build

FULL_SHA="d418782e6ea21928e2aabef149e0bb1f10268ce210e930b807ac69fb1b0067ff"
NEXT_SHA="8ab6f437853d1ba3fcc22f919ba7a459aa39f445a96ef673776268eb67c0582f"
SOURCE=0xbf0108ca
EXPECTED=(0x3eed61cc,0x3eed61d0,0xc09129e3)
def owned():return owned_fixture()+inst_words(0x01000600,0x1c9dc910,0x0001c800,0x0001c800)

def controls(raw):
    assert hashlib.sha256(raw[:0x120]).hexdigest()==FULL_SHA
    assert hashlib.sha256(raw[0x110:0x120]).hexdigest()==NEXT_SHA
    a=Fraction(val(SOURCE));p=a*9
    fused=ref_round(p+5);prod=ref_round(p);separate=ref_round(Fraction(val(prod))+5)
    assert (fused,separate,prod)==EXPECTED
    assert Fraction(val(fused))==p+5 # fused model mathematically exact
    assert separate-fused==4
    assert ninth_mad_models(val(SOURCE),0x41100000,0x40a00000)==EXPECTED
    p=decode_ninth_mad_audit(raw);prev=decode_tainted_add_prefix(raw)
    refs=[[reference_models(i,a) for i in range(257)] for a in range(2)]
    early=late=0
    for i,j in product(range(257),repeat=2):
        uv=(i/256,j/256)
        f0,u0=refs[0][i];f1,u1=refs[1][j]
        if f0!=u0 or f1!=u1:
            try:p.execute(uv)
            except Unsupported as exc:assert "fifth MAD fused/unfused" in str(exc)
            else:raise AssertionError("earlier divergent fifth advanced")
            early+=1;continue
        obs=p.audit(uv);before=prev.execute(uv)
        assert obs.before==before
        assert (obs.offset,obs.opcode,obs.mathematical_candidates,obs.separate_product_word,obs.reason)==(
                0xf0,4,EXPECTED[:2],EXPECTED[2],DIVERGENCE)
        assert (obs.before.retired,obs.before.verified_prefix,obs.before.sticky_taint,obs.before.stop_offset)==(8,3,TAINT,0xf0)
        assert obs.before.steps[-1].full_r0_r1[0][3] is None
        try:p.execute(uv)
        except Unsupported as exc:assert str(exc)==DIVERGENCE
        else:raise AssertionError("divergent ninth advanced")
        late+=1
    assert (early,late)==(58049,8000)
    for off,bit in product(range(0x120),range(8)):
        mutation=bytearray(raw[:0x120]);mutation[off]^=1<<bit
        reject(lambda:decode_ninth_mad_audit(mutation))
    for n in range(0x120):reject(lambda:decode_ninth_mad_audit(raw[:n]))
    for b in (None,float('nan'),float('inf'),0.,val(SOURCE-1),val(SOURCE+1)):
        reject(lambda:ninth_mad_models(b,0x41100000,0x40a00000))
    reject(lambda:ninth_mad_models(val(SOURCE),0x41100001,0x40a00000))
    reject(lambda:ninth_mad_models(val(SOURCE),0x41100000,0x40a00001))
    print("Actual ninth MAD: ZERO admissions, 8000/8000 prior admitted pairs explicitly refuse at +0xf0; 58049 refuse earlier fifth")
    print("Independent midpoint proof: source 0xbf0108ca *9 +5; fused 0x3eed61cc (exact mathematical sum), rounded product 0xc09129e3 then separate sum 0x3eed61d0; 4 ULP apart")
    print("No destination write: R0.w remains undefined, all prior full/half state unchanged, modeled retired8, exact prefix3 and taint retained")
    print("2304 single-bit mutations and 288 truncations refused; actual next MOV +0x110 pinned, never executed")

def vulkan_refs(args):
    worker,cc,validator=args
    base="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
vec4 old=uintBitsToFloat(operands[4*i]);
"""
    with tempfile.TemporaryDirectory() as d:
        root=Path(d);inputs=root/'input.be32';result=root/'out.be32'
        # Actual source and both literal operands supplied independently;
        # padding sentinels never read as guest data.
        operand=(SOURCE,0x41100000,0x40a00000,MARK)
        inputs.write_bytes(struct.pack('>16I',*operand,*(MARK for _ in range(12)))*1026)
        spv=build(base+'values[i]=operands[4*i];}',"comp",root,cc,validator)
        device,_=call([worker,spv,result,inputs])
        assert result.read_bytes()==struct.pack('>4I',*operand)*1026
        for mode,body in (
            ('explicit_fma','float candidate=fma(old.x,old.y,old.z);'),
            ('precise_separate','precise float p=old.x*old.y;precise float candidate=p+old.z;')):
            spv=build(base+body+f'values[i]=uvec4(floatBitsToUint(candidate),{MARK}u,{MARK}u,{MARK}u);}}',"comp",root,cc,validator)
            words=struct.unpack('<'+'I'*(spv.stat().st_size//4),spv.read_bytes())
            pos=5;adds=set();muls=set();precise=set();ext_imports=set();fma_sets=set()
            while pos<len(words):
                n,op=words[pos]>>16,words[pos]&65535
                assert n and pos+n<=len(words)
                if op==11 and n>=3:
                    name=struct.pack('<'+'I'*(n-2),*words[pos+2:pos+n]).split(bytes([0]),1)[0]
                    if name==b'GLSL.std.450':ext_imports.add(words[pos+1])
                if op==12 and n>=5 and words[pos+4]==50:fma_sets.add(words[pos+3])
                if op==129:adds.add(words[pos+2])
                if op==133:muls.add(words[pos+2])
                if op==71 and n>=3 and words[pos+2]==42:precise.add(words[pos+1])
                pos+=n
            if mode=='explicit_fma':assert ext_imports&fma_sets
            else:assert muls and adds and muls|adds<=precise
            device2,_=call([worker,spv,result,inputs]);assert device2==device
            rows=list(struct.iter_unpack('>4I',result.read_bytes()));assert len(rows)==1026
            assert all(row[1:]==(MARK,)*3 for row in rows)
            f=sum(row[0]==EXPECTED[0] for row in rows)
            u=sum(row[0]==EXPECTED[1] for row in rows)
            outside=len(rows)-f-u
            print(f"{mode}: fused-model {f}, separate-model {u}, outside both {outside}; isolated host probe only")
            if mode=='precise_separate':assert u==1026
            assert outside==0
        print(device.decode().strip())
        print("4104/4104 independent operand identity words; no host result selects a PS3 model or retires ninth MAD")

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("--elf",type=Path)
    parser.add_argument("--vulkan",nargs=3,metavar=("RAW_WORKER","GLSLANG","SPIRV_VAL"));args=parser.parse_args()
    raw=original(args.elf) if args.elf else owned()
    controls(raw)
    if args.vulkan:vulkan_refs(args.vulkan)
    if args.elf:assert hashlib.sha256(args.elf.read_bytes()).hexdigest()==ELF_SHA
    print("Actual pinned public ELF verified" if args.elf else "Owned canonical fixture verified")
if __name__=="__main__":main()
