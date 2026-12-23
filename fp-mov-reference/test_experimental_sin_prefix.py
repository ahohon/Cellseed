"""Opt-in uncalibrated analytic SIN model for actual static4 natural prefix."""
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
from natural_sin_prefix import TAINT,decode_experimental_sin_prefix,host_analytic_sin
from replay import call,build
from test_natural_prefix import original,owned_prefix,ELF_SHA,MARK,bits,oracle,samples

EXTRA_SHA=("3ec448bae9e2ba0acf3dff1fa42b82b3a24533cfb3fff2e6346fae1cf7cfd4f8",
           "2838d1b9dd7c2f30613ff64d000747e3f1d46922bbac70d833cfd8e7e7be1aa2")
PREFIX144_SHA="8404ee09f0ede380f3067def7182bf40197c50478b4b8c9feb42aae21f976c30"
ACTUAL_CONSTANTS=(2.,.5,30.,720.,480.)
HOST_DIAGNOSTIC_LIMIT=Fraction(1,2**20)

def original_extended(elf):
    raw=original(elf)
    assert hashlib.sha256(raw[:0x90]).hexdigest()==PREFIX144_SHA
    assert tuple(hashlib.sha256(raw[p:p+16]).hexdigest() for p in (0x70,0x80))==EXTRA_SHA
    print("Actual fourth SIN +0x60 remains unchanged; fifth actual MAD +0x70/literal +0x80 pinned, unsupported non-Q8 coefficients; 144-byte prefix SHA",PREFIX144_SHA)
    return raw

def owned_extended(values=ACTUAL_CONSTANTS):
    return owned_prefix(values)+inst_words(0x04000602,0x1c9dc800,0x00000802,0x00015402)+inst_words(0x3ab60b61,0x3b088889,0xbf000000,0x00000000)

def val(w):return struct.unpack(">f",struct.pack(">I",w))[0]
def order(w):return (~w&0xffffffff) if w>>31 else w|0x80000000

def taylor_bracket(n):
    # Independently calculated exact rational Taylor terms, no host
    # sine, no floating-point range reduction. With 128 terms retained,
    # from the next term onward their absolute magnitudes strictly
    # decrease for every integer 0..32 (ratio <=1024/(256*257)<1),
    # and signs alternate. Hence the exact mathematical sine lies
    # between the partial sum and partial sum plus next term.
    assert 0<=n<=32 and int(n)==n
    x=Fraction(n);term=x;total=term
    for k in range(1,128):
        term*=-(x*x)/((2*k)*(2*k+1));total+=term
    following=term*(-x*x)/((2*128)*(2*128+1))
    assert abs(following)<=abs(term)
    lo=min(total,total+following);hi=max(total,total+following)
    assert hi-lo<Fraction(1,2**100)
    return lo,hi

def certified_word(lo,hi):
    # Select a candidate, then prove the entire rational interval lies
    # strictly inside its actual binary32 nearest-rounding cell.
    w=bits(float((lo+hi)/2));v=Fraction(val(w))
    if w==0:
        low_mid=-Fraction(1,2**150);high_mid=Fraction(1,2**150)
    else:
        prev=val(w+1 if w>>31 else w-1);nxt=val(w-1 if w>>31 else w+1)
        low_mid=(Fraction(prev)+v)/2;high_mid=(Fraction(nxt)+v)/2
    assert low_mid<lo<=hi<high_mid,(w,lo,hi)
    return w
def benchmarks():
    return {n:(lo,hi,certified_word(lo,hi)) for n in range(33) for lo,hi in (taylor_bracket(n),)}
def bound_error(value,entry):
    lo,hi,_=entry;x=Fraction(value)
    return max(abs(x-lo),abs(x-hi))
def reject(fn):
    try:fn()
    except Unsupported:return
    raise AssertionError("invalid experimental SIN prefix accepted")

def cpu_controls(raw,refs):
    strict=decode_natural_prefix(raw);experimental=decode_experimental_sin_prefix(raw)
    errors=[]
    for n,entry in refs.items():
        out=host_analytic_sin(float(n));assert bits(out)==entry[2]
        errors.append(bound_error(out,entry))
    print(f"Host analytic SIN: 33/33 correctly rounded binary32 words versus certified Taylor intervals; max mathematical abs-error bound {float(max(errors)):.10g}; actual31 raw 0x{refs[31][2]:08x}, bound {float(errors[31]):.10g}; NOT PS3 calibration")
    for i,j in product(range(257),repeat=2):
        uv=(i/256,j/256);before=strict.execute(uv);got=experimental.execute(uv)
        assert before.retired==3 and before.stop_offset==0x60 and before.stop_opcode==0x23
        assert got.steps[:3]==before.steps
        assert (got.retired,got.verified_prefix,got.stop_offset,got.stop_opcode,got.sticky_taint)==(4,3,0x70,4,TAINT)
        assert got.step_quality==("EXACT","EXACT","EXACT",TAINT)
        r0=got.steps[-1].bank[0];prev=before.steps[-1].bank[0]
        assert r0[:2]==prev[:2] and bits(r0[2])==refs[31][2] and r0[3] is None
        assert got.steps[-1].bank[1:]==before.steps[-1].bank[1:] and got.steps[-1].defined_masks==(7,0,0,0)
    # Strict profile remains unaffected even when experimental boundary
    # does not admit a modified next MAD or a non-domain angle.
    for offset,byte,bit in product((0x70,0x80),range(16),range(8)):
        mutation=bytearray(raw[:0x90]);mutation[offset+byte]^=1<<bit
        reject(lambda:decode_experimental_sin_prefix(mutation))
        assert decode_natural_prefix(mutation).execute((.25,.75)).retired==3
    for n in range(0x90):reject(lambda:decode_experimental_sin_prefix(raw[:n]))
    for val_bad in (None,float('nan'),float('inf'),-float('inf'),-1.,33.,.5,-0.,.1):reject(lambda:host_analytic_sin(val_bad))
    for values in ((1.,.5,0.,720.,480.),(1.,1.,-2.,720.,480.),(2.,.5,32.,720.,480.)):
        mod=owned_extended(values);p=decode_experimental_sin_prefix(mod)
        reject(lambda:p.execute((.25,.75)))
        assert decode_natural_prefix(mod).execute((.25,.75)).retired==3
    for n in range(33):
        mod=owned_extended((0.,0.,float(n),720.,480.));o=decode_experimental_sin_prefix(mod).execute((.25,.75))
        assert o.verified_prefix==3 and o.sticky_taint==TAINT and bits(o.steps[-1].bank[0][2])==refs[n][2]
        # Even exact analytic zero remains experimental.
    print("Experimental prefix 66049 exhaustive actual TEX0 pairs; strict stop intact; 256 next-boundary mutations,144 truncations, integer-angle domain and sticky quality incl zero PASS")

def report_gpu(label,words,angles,refs):
    errors=[];ulps=[];exact=0
    for w,n in zip(words,angles):
        entry=refs[n];v=val(w);err=bound_error(v,entry)
        assert err<=HOST_DIAGNOSTIC_LIMIT,(label,n,w,float(err))
        errors.append(err);ulps.append(abs(order(w)-order(entry[2])))
        exact+=w==entry[2]
    print(f"{label}: {exact}/{len(words)} equal certified mathematical binary32 rounding; {len(words)-exact} differing; max ULP {max(ulps)}; mathematical abs-error bound {float(max(errors)):.10g}; host diagnostic only, NOT physical RSX")
    return exact,len(words)-exact,max(ulps),max(errors)

def raw_refs(root,args,raw,refs):
    if not args:return
    worker,cc,valtool=args;uvs=list(samples());assert len(uvs)==1026
    marker=f"{MARK}u"
    base="""#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
 """
    # Independent dynamic angle input. This avoids inferring shader
    # runtime sine behavior from constant-folded sin(31) alone.
    angles=[i%33 for i in range(1026)];dynamic=root/"dynamic-angles.be32"
    dynamic.write_bytes(b"".join(struct.pack(">16I",bits(float(n)),*(MARK for _ in range(15))) for n in angles))
    ident=base+f" uvec4 outv=uvec4({marker}); outv.x=floatBitsToUint(uintBitsToFloat(operands[4*i].x)); values[i]=outv; }}"
    spv=build(ident,"comp",root,cc,valtool);out=root/"dynamic-identity.be32"
    call([worker,spv,out,dynamic]);assert out.read_bytes()==b"".join(struct.pack(">4I",bits(float(n)),MARK,MARK,MARK) for n in angles)
    shader=base+f" float angle=uintBitsToFloat(operands[4*i].x); uvec4 outv=uvec4({marker}); outv.x=floatBitsToUint(sin(angle)); values[i]=outv; }}"
    spv=build(shader,"comp",root,cc,valtool);out=root/"dynamic-sin.be32";call([worker,spv,out,dynamic])
    dynamic_rows=list(struct.iter_unpack(">4I",out.read_bytes()));assert len(dynamic_rows)==1026
    assert all(r[1:]==(MARK,MARK,MARK) for r in dynamic_rows)
    report_gpu("Vulkan dynamic integer angles", [r[0] for r in dynamic_rows],angles,refs)
    print("Dynamic input identity 1026/1026 exact; 3078 separate markers unchanged")
    angle31=next(r[0] for r,n in zip(dynamic_rows,angles) if n==31)
    print(f"Vulkan dynamic actual-angle31 raw 0x{angle31:08x}, bound {float(bound_error(val(angle31),refs[31])):.10g}")

    # Genuine natural prefix fourth step. All samples verified through
    # strict and opt-in CPU before dispatch. No uninitialized lane reads.
    p=decode_experimental_sin_prefix(raw);expect=[p.execute(uv) for uv in uvs]
    assert all(o.verified_prefix==3 and o.sticky_taint==TAINT for o in expect)
    operands=root/"tex-operands.be32"
    operands.write_bytes(b"".join(struct.pack(">16I",bits(u),bits(v),*(MARK for _ in range(14))) for u,v in uvs))
    ident=base+f" uvec4 outv=uvec4({marker}); outv.xy=floatBitsToUint(uintBitsToFloat(operands[4*i].xy)); values[i]=outv; }}"
    spv=build(ident,"comp",root,cc,valtool);out=root/"tex-identity.be32";call([worker,spv,out,operands])
    assert out.read_bytes()==b"".join(struct.pack(">4I",bits(u),bits(v),MARK,MARK) for u,v in uvs)
    for reg in range(4):
        text=base+" vec2 tex_xy=uintBitsToFloat(operands[4*i].xy); vec4 r0;"+p.glsl_statements(4)+f" uvec4 outv=uvec4({marker});"
        if reg==0:text+="outv.xyz=floatBitsToUint(r0.xyz);"
        text+="values[i]=outv;}"
        spv=build(text,"comp",root,cc,valtool);out=root/f"natural-reg{reg}.be32"
        call([worker,spv,out,operands]);rows=list(struct.iter_unpack(">4I",out.read_bytes()));assert len(rows)==1026
        if reg==0:
            for r,o in zip(rows,expect):
                cpu=o.steps[-1].bank[0]
                assert r[:2]==tuple(bits(v) for v in cpu[:2]) and r[3]==MARK
            report_gpu("Vulkan natural fourth actual SIN", [r[2] for r in rows],[31]*1026,refs)
            print(f"Vulkan natural fourth actual31 raw 0x{rows[0][2]:08x}; verified prefix still3, experimental taint retained")
        else:assert all(r==(MARK,)*4 for r in rows)
    print("Natural fourth step 2052 exact inherited coordinate words, 1026 analytic SIN diagnostic words, 13338 separate undefined-lane markers unchanged; input identity2052/2052")

def main():
    a=argparse.ArgumentParser(description=__doc__);a.add_argument("--elf",type=Path);a.add_argument("--vulkan",nargs=3,metavar=("RAW_WORKER","GLSLANG","SPIRV_VAL"));p=a.parse_args()
    raw=original_extended(p.elf) if p.elf else owned_extended();refs=benchmarks();cpu_controls(raw,refs)
    with tempfile.TemporaryDirectory() as d:raw_refs(Path(d),p.vulkan,raw,refs)
    if p.elf:assert hashlib.sha256(p.elf.read_bytes()).hexdigest()==ELF_SHA
    print("Strict original SIN refusal preserved; explicit analytic experimental step4 then actual next MAD +0x70 refused; no PS3 precision or frame claim")
if __name__=="__main__":main()
