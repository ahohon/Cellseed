"""Natural fifth original MAD: agreement-only subset of possible IEEE binary32 models."""
import argparse
import hashlib
from fractions import Fraction
from itertools import product
from pathlib import Path
import struct
import tempfile
from fixtures import inst_words
from fp import Unsupported
from natural_prefix import decode_natural_prefix
from natural_sin_prefix import TAINT,decode_experimental_sin_prefix
from natural_mad_agreement import (decode_agreement_mad_prefix,round_binary32_word,fifth_mad_models,
                                   MAD_AGREEMENT_QUALITY)
from replay import call,build
from test_experimental_sin_prefix import original_extended,owned_extended,benchmarks,bound_error,reject
from test_natural_prefix import ELF_SHA,MARK,bits

COEFFICIENTS=(0x3ab60b61,0x3b088889);SCALES=(720,480)
STOP_SHAS=("7c9da8e01f0b01d253348284aef85bdf2cfbf5963acac7155302063553a9607b",
           "58987b88697a4ed1257ad74cdf58dfe2a1a886f29788ef04ea303bb10363548d")
PREFIX176_SHA="a66a5dc12557868e87b28af15a4cc5421dcdccaa63141d831740af64c40609e0"

def original(elf):
    raw=original_extended(elf)
    assert hashlib.sha256(raw[:0xb0]).hexdigest()==PREFIX176_SHA
    assert tuple(hashlib.sha256(raw[p:p+16]).hexdigest() for p in (0x90,0xa0))==STOP_SHAS
    print("Actual original fifth MAD +0x70 unchanged; sixth MUL +0x90/literal +0xa0 pinned unsupported boundary; 176-byte prefix SHA",PREFIX176_SHA)
    return raw

def owned(values=(2.,.5,30.,720.,480.)):
    return owned_extended(values)+inst_words(0x02001802,0x1c9d5400,0x00008002,0x0001c800)+inst_words(0x3d4ccccd,0x3c23d70a,0,0)
def val(w):return struct.unpack(">f",struct.pack(">I",w))[0]

def ref_round(x):
    """Independent host candidate certified by exact neighboring midpoint cells."""
    x=Fraction(x)
    w=bits(float(x));v=Fraction(val(w))
    if w==0:
        assert -Fraction(1,2**150)<=x<=Fraction(1,2**150)
    else:
        prev=val(w+1 if w>>31 else w-1);nxt=val(w-1 if w>>31 else w+1)
        lo=(Fraction(prev)+v)/2;hi=(Fraction(nxt)+v)/2
        assert lo<=x<=hi,(x,w)
        if x in (lo,hi):assert w&1==0  # ties choose even low significand bit
    return w

def reference_models(i,axis):
    # All coefficients are decoded from their independent pinned bits,
    # products formed as exact rational dyadics, ties certified above.
    a=Fraction(i*SCALES[axis],256);coef=Fraction(val(COEFFICIENTS[axis]))
    prod=a*coef
    fused=ref_round(prod-Fraction(1,2))
    separate=ref_round(Fraction(val(ref_round(prod)))-Fraction(1,2))
    return fused,separate

def cpu_controls(raw):
    profile=decode_agreement_mad_prefix(raw);previous=decode_experimental_sin_prefix(raw);strict=decode_natural_prefix(raw)
    models=[[reference_models(i,axis) for i in range(257)] for axis in range(2)]
    for axis,i in product(range(2),range(257)):
        assert fifth_mad_models(i*SCALES[axis]/256,COEFFICIENTS[axis])==models[axis][i]
    # Nearest-even rounding checks at adjacent ordinary normal values.
    for sign,offset in product((1,-1),range(16)):
        x=sign*(Fraction(1)+Fraction(offset*2+1,2**24))
        assert round_binary32_word(x)==ref_round(x)
        assert round_binary32_word(x+sign*Fraction(1,2**30))==ref_round(x+sign*Fraction(1,2**30))
    accepted_axes=[[i for i,(f,u) in enumerate(axis) if f==u] for axis in models]
    assert tuple(map(len,accepted_axes))==(80,100)
    admitted=refused=0;host31=benchmarks()[31][2]
    for i,j in product(range(257),repeat=2):
        uv=(i/256,j/256)
        f0,u0=models[0][i];f1,u1=models[1][j]
        if f0!=u0 or f1!=u1:
            try:profile.execute(uv)
            except Unsupported as exc:assert "fused/unfused binary32 models diverge" in str(exc)
            else:raise AssertionError("divergent actual fifth MAD accepted")
            refused+=1
        else:
            got=profile.execute(uv);before=previous.execute(uv)
            assert got.steps[:4]==before.steps and got.verified_prefix==3 and got.sticky_taint==TAINT
            assert got.retired==5 and got.stop_offset==0x90 and got.stop_opcode==2
            assert got.step_quality[-1]==MAD_AGREEMENT_QUALITY
            last=got.steps[-1];assert (last.offset,last.next_offset,last.opcode,last.defined_masks)==(0x70,0x90,4,(7,3,0,0))
            assert last.bank[0]==before.steps[-1].bank[0] and bits(last.bank[0][2])==host31
            assert tuple(bits(x) for x in last.bank[1][:2])==(f0,f1)
            assert last.bank[1][2:]==(None,None) and last.bank[2:]==before.steps[-1].bank[2:]
            admitted+=1
    assert (admitted,refused)==(8000,58049)
    mid=(models[0][128],models[1][128])
    assert mid[0][0]!=mid[0][1] and mid[1][0]!=mid[1][1] and mid[0][1]==mid[1][1]==0
    reject(lambda:profile.execute((.5,.5)))
    assert previous.execute((.5,.5)).retired==4 and strict.execute((.5,.5)).retired==3
    for bad in (None,float('nan'),float('inf'),-0.,.1,-1.,721.):
        reject(lambda:fifth_mad_models(bad,COEFFICIENTS[0]))
    reject(lambda:fifth_mad_models(0.,0x3f800000))
    # Next unsupported MUL and literal must remain the original profile.
    for offset,byte,bit in product((0x90,0xa0),range(16),range(8)):
        mutation=bytearray(raw[:0xb0]);mutation[offset+byte]^=1<<bit
        reject(lambda:decode_agreement_mad_prefix(mutation))
        assert decode_experimental_sin_prefix(mutation).execute((.25,.25)).retired==4
    for n in range(0xb0):reject(lambda:decode_agreement_mad_prefix(raw[:n]))
    reject(lambda:decode_agreement_mad_prefix(owned((2.,.5,30.,640.,360.))))
    print(f"Fifth MAD model agreement x80/257, y100/257; exhaustive66049 pairs: {admitted} admitted, {refused} explicit divergence refusals. Midpoint fused bits 0x{mid[0][0]:08x}/0x{mid[1][0]:08x}, unfused both +0. Independent rounding-cell checks, 256 next-boundary mutations/176 truncations, strict and prior experimental profiles preserved.")
    return models,accepted_axes

def verify_spv(spv,mode,only_mad=False):
    words=struct.unpack("<"+"I"*(spv.stat().st_size//4),spv.read_bytes())
    i=5;no_contract=set();mul=set();add=set();ext_imports=set();fma_sets=set()
    while i<len(words):
        n=words[i]>>16;opcode=words[i]&65535;assert n and i+n<=len(words)
        if opcode==11 and n>=3:
            name=struct.pack("<"+"I"*(n-2),*words[i+2:i+n]).split(bytes([0]),1)[0]
            if name==b"GLSL.std.450":ext_imports.add(words[i+1])
        if opcode==71 and n>=3 and words[i+2]==42:no_contract.add(words[i+1])
        if opcode==133:mul.add(words[i+2])
        if opcode==129:add.add(words[i+2])
        if opcode==12 and n>=5 and words[i+4]==50:fma_sets.add(words[i+3])
        i+=n
    fma=bool(ext_imports&fma_sets)
    if mode=="explicit_fma":assert fma
    elif mode=="precise_unfused":
        assert mul&no_contract and add&no_contract
        if only_mad:assert (mul|add)<=no_contract and not fma
    if not only_mad:
        # The actual preceding scale MUL must have a precision boundary
        # in every diagnostic mode, not merely the final separate MAD.
        assert mul&no_contract
        if mode in ("production","precise_unfused"):assert add&no_contract

def raw_refs(root,args,raw,models,axes):
    if not args:return
    worker,cc,valtool=args;marker=f"{MARK}u"
    base="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
 """
    # Arithmetic probes include divergent candidate models, not
    # admitted natural-prefix executions. Input actual scaled coordinates.
    probes=[(i%257,(i*73)%257) for i in range(1026)]
    operands=root/"model-probe.be32"
    operands.write_bytes(b"".join(struct.pack(">16I",bits(i*720/256),bits(j*480/256),*(MARK for _ in range(14))) for i,j in probes))
    c0,c1=(repr(val(w)) for w in COEFFICIENTS);coeff=f"vec2({c0},{c1})"
    header=base+" vec2 coord=uintBitsToFloat(operands[4*i].xy); "
    body=(f"vec2 res=fma(coord,{coeff},vec2(-0.5));",
          f"precise vec2 p=coord*{coeff};precise vec2 res=p+vec2(-0.5);")
    for modeidx,(mode,stmt) in enumerate(zip(("explicit_fma","precise_unfused"),body)):
        text=header+stmt+f" uvec4 outv=uvec4({marker}); outv.xy=floatBitsToUint(res); values[i]=outv; }}"
        spv=build(text,"comp",root,cc,valtool);verify_spv(spv,mode,True)
        out=root/f"probe-{mode}.be32";call([worker,spv,out,operands])
        golden=b"".join(struct.pack(">4I",models[0][i][modeidx],models[1][j][modeidx],MARK,MARK) for i,j in probes)
        recorded=list(struct.iter_unpack(">4I",out.read_bytes()))
        expected=list(struct.iter_unpack(">4I",golden))
        assert len(recorded)==len(expected)
        mismatches=[];fused_count=separate_count=both_count=outside_count=0
        for row,(i,j),want in zip(recorded,probes,expected):
            assert row[2:]==(MARK,MARK)
            for axis,index in enumerate((i,j)):
                f,u=models[axis][index];v=row[axis]
                if v==f==u:both_count+=1
                elif v==f:fused_count+=1
                elif v==u:separate_count+=1
                else:outside_count+=1
                if v!=want[axis]:mismatches.append((axis,index,hex(v),hex(f),hex(u)))
        print(f"Independent {mode} arithmetic probes: requested-model exact {2052-len(mismatches)}/2052; both-agree {both_count}, fused-only {fused_count}, separate-only {separate_count}, outside both {outside_count}; divergent cases are NOT admitted prefix executions")
        if mismatches:print(f"{mode} first differing measured words {mismatches[:8]}")
        assert outside_count==0
        if mode=="precise_unfused":assert not mismatches
    # Actual prefix only on preflighted agreement subset, all prior
    # tainted SIN results kept as analytic diagnostics.
    ax,ay=axes;accepted=[(ax[i%len(ax)],ay[(i*37)%len(ay)]) for i in range(1026)]
    p=decode_agreement_mad_prefix(raw);expect=[p.execute((i/256,j/256)) for i,j in accepted]
    assert all(o.retired==5 and o.verified_prefix==3 and o.sticky_taint==TAINT for o in expect)
    operands=root/"natural-operands.be32";operands.write_bytes(b"".join(struct.pack(">16I",bits(i/256),bits(j/256),*(MARK for _ in range(14))) for i,j in accepted))
    identity=base+f" uvec4 outv=uvec4({marker});outv.xy=floatBitsToUint(uintBitsToFloat(operands[4*i].xy));values[i]=outv;}}"
    spv=build(identity,"comp",root,cc,valtool);out=root/"identity.be32";call([worker,spv,out,operands])
    assert out.read_bytes()==b"".join(struct.pack(">4I",bits(i/256),bits(j/256),MARK,MARK) for i,j in accepted)
    ref31=benchmarks()[31];errors=[]
    for mode,reg in product(("production","explicit_fma","precise_unfused"),range(4)):
        text=base+" vec2 tex_xy=uintBitsToFloat(operands[4*i].xy);vec4 r0,r1;"+p.glsl_statements(5,mode)+f" uvec4 outv=uvec4({marker});"
        if reg==0:text+="outv.xyz=floatBitsToUint(r0.xyz);"
        if reg==1:text+="outv.xy=floatBitsToUint(r1.xy);"
        text+="values[i]=outv;}"
        spv=build(text,"comp",root,cc,valtool)
        if reg==1:verify_spv(spv,mode)
        out=root/f"natural-{mode}-reg{reg}.be32";call([worker,spv,out,operands])
        rows=list(struct.iter_unpack(">4I",out.read_bytes()));assert len(rows)==1026
        if reg==0:
            for row,obs in zip(rows,expect):
                cpu=obs.steps[-1].bank[0]
                assert row[:2]==tuple(bits(v) for v in cpu[:2]) and row[3]==MARK
                error=bound_error(val(row[2]),ref31);assert error<=Fraction(1,2**20);errors.append(error)
        elif reg==1:
            for index,(row,obs) in enumerate(zip(rows,expect)):
                wanted=tuple(bits(v) for v in obs.steps[-1].bank[1][:2])
                assert row[:2]==wanted and row[2:]==(MARK,MARK),(mode,index,accepted[index],tuple(hex(v) for v in row[:2]),tuple(hex(v) for v in wanted))
        else:assert all(row==(MARK,)*4 for row in rows)
    print(f"Actual natural fifth agreement-only 1026 preflighted pairs x3 modes: 6156/6156 exact new R1.xy, 6156/6156 exact inherited R0.xy, 3078 analytic SIN diagnostics max mathematical bound {float(max(errors)):.10g} NOT PS3, 33858 separate undefined diagnostic markers unchanged; input identity2052/2052")

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=3,metavar=("RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    raw=original(p.elf) if p.elf else owned();models,axes=cpu_controls(raw)
    with tempfile.TemporaryDirectory() as d:raw_refs(Path(d),p.vulkan,raw,models,axes)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print("Actual fifth original MAD admitted only in mathematical agreement subset; verified_prefix3, sticky analytic SIN taint, actual next MUL refused; no PS3 rounding/full shader/frame claim")
if __name__=="__main__":main()
