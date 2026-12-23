"""Independent exact dyadic rounding and snapshot-liveness proof for actual eighth ADD."""
import argparse
from fractions import Fraction
import hashlib
import struct
import tempfile
from itertools import product
from pathlib import Path
from fixtures import inst_words
from fp import Unsupported
from natural_sin_prefix import TAINT
from natural_half_mul import decode_half_mul_prefix
from natural_tainted_add import decode_tainted_add_prefix,eighth_add,QUALITY
from test_agreement_mad_prefix import original,reference_models,ref_round,val
from test_natural_half_mul import owned
from test_experimental_sin_prefix import taylor_bracket,reject
from test_natural_prefix import ELF_SHA,bits,MARK
from replay import call,build

FULL_SHA="17e22fa64b29be9e685696add8e04b84fee275e89b3719a5d81d5e6396cb9609"
NEXT_SHA=("74e136b731539cdc995c33830c61a08f654245c5a97d2d4e356f8c5e15a0c7f1",
          "e333943a6b4c74d16074cd27fff3fe3e3cbb2fa78e5f7f985b9d54ff2634a1bd")
EXPECTED=(0xbf0108ca,0xbf052bf3)

def owned_fixture():
    return (owned()+inst_words(0x04001000,0x1c9d5404,2,0xaa02)
            +inst_words(0x41100000,0x40a00000,0,0))

def controls(raw):
    assert hashlib.sha256(raw[:0x110]).hexdigest()==FULL_SHA
    assert tuple(hashlib.sha256(raw[p:p+16]).hexdigest() for p in (0xf0,0x100))==NEXT_SHA
    # Independent adjacent binary32 cell proof of exact dyadic sums.
    src=(0xbb846522,0xbca57e6b)
    exact=tuple(Fraction(val(w))-Fraction(1,2) for w in src)
    expect=tuple(ref_round(x) for x in exact)
    assert expect==EXPECTED
    errors=tuple(abs(x-Fraction(val(w))) for x,w in zip(exact,expect))
    assert all(0<e<Fraction(1,2**25) for e in errors)
    # Both RNE and toward-zero give the same *mathematical* word here,
    # but no physical RSX behavior is inferred. Keep the adjacent interval.
    for x,w in zip(exact,expect):
        assert Fraction(val(w+1))<x<Fraction(val(w))
    # Bound analytic model propagation relative to real-valued mathematical
    # sin(31)*binary32 coeff - 0.5, not a physical RSX result.
    lo,hi=taylor_bracket(31)
    cs=(Fraction(val(0x3c23d70a)),Fraction(val(0x3d4ccccd)))
    bounds=tuple(max(abs(Fraction(val(w))-(lo*c-Fraction(1,2))),
                     abs(Fraction(val(w))-(hi*c-Fraction(1,2)))) for w,c in zip(expect,cs))
    assert all(0<b<Fraction(1,2**25) for b in bounds)
    p=decode_tainted_add_prefix(raw);prev=decode_half_mul_prefix(raw)
    refs=[[reference_models(i,a) for i in range(257)] for a in range(2)]
    admit=refuse=0
    for i,j in product(range(257),repeat=2):
        uv=(i/256,j/256)
        f0,u0=refs[0][i];f1,u1=refs[1][j]
        if f0!=u0 or f1!=u1:
            try:p.execute(uv)
            except Unsupported as exc:assert "fused/unfused" in str(exc)
            else:raise AssertionError("divergent fifth advanced")
            refuse+=1;continue
        prior=prev.execute(uv);got=p.execute(uv);last=got.steps[-1];old=prior.steps[-1]
        assert got.steps[:-1]==prior.steps and got.step_quality[:-1]==prior.step_quality
        assert got.step_quality[-1]==QUALITY
        assert (got.retired,got.verified_prefix,got.sticky_taint,got.stop_offset,got.stop_opcode)==(8,3,TAINT,0xf0,4)
        assert (last.offset,last.next_offset,last.opcode)==(0xd0,0xf0,3)
        assert last.full_r0_r1[0]==old.full_r0_r1[0]
        assert tuple(bits(x) for x in last.full_r0_r1[1])==(f0,f1,*EXPECTED)
        assert last.full_defined_masks==old.full_defined_masks==(7,15)
        assert last.uninterpreted_full_regs==old.uninterpreted_full_regs==(2,3)
        assert (last.half_register,last.half_words,last.half_defined_mask,last.conversion_bounds)==(
                old.half_register,old.half_words,old.half_defined_mask,old.conversion_bounds)
        # Reject the classic overlapping sequential write bug: old R1.z/w
        # are swapped from the original immutable snapshot, not updated z.
        wrong=ref_round(Fraction(val(EXPECTED[0]))-Fraction(1,2))
        assert wrong!=EXPECTED[1] and bits(last.full_r0_r1[1][3])!=wrong
        admit+=1
    assert (admit,refuse)==(8000,58049)
    for off,bit in product(range(0x110),range(8)):
        mutation=bytearray(raw[:0x110]);mutation[off]^=1<<bit
        reject(lambda:decode_tainted_add_prefix(mutation))
    for n in range(0x110):reject(lambda:decode_tainted_add_prefix(raw[:n]))
    for b in (None,float("nan"),float("inf"),-0.,0.,val(src[0]-1),val(src[1]+1)):
        reject(lambda:eighth_add(b,0xbf000000))
    for b in (0,0x3f000000,0xbf000001):
        reject(lambda:eighth_add(val(src[0]),b))
    print("Actual eighth ADD: 8000/66049 admitted, 58049 previous MAD refusals; 16000 new R1.zw modeled words")
    print(f"Independent midpoint proof 0x{expect[0]:08x}/0x{expect[1]:08x}, analytic propagation bounds {float(bounds[0]):.12g}/{float(bounds[1]):.12g}; no physical calibration")
    print("Swapped overlapping R1.zw read from old snapshot; H4 projection/bounds and R0/R1.xy unchanged; R2/R3 interpretation withheld")
    print("2176 single-bit mutations and 272 truncations refused; exact prefix3 and taint retained; actual MAD +0xf0 unsupported")

def vulkan_refs(raw,args):
    # Isolated real host dispatch of the actual ADD on independently
    # supplied modeled input registers. This is not a full-prefix probe.
    worker,cc,validator=args
    models=[[reference_models(i,a) for i in range(257)] for a in range(2)]
    axes=[[f for f,u in axis if f==u] for axis in models]
    assert tuple(map(len,axes))==(80,100)
    pairs=[(axes[0][i%80],axes[1][(i*37)%100]) for i in range(1026)]
    src=[(*xy,0xbca57e6b,0xbb846522) for xy in pairs]
    out=[(*xy,*EXPECTED) for xy in pairs]
    # Explicit readback of snapshot input and separate actual output.
    base='''#version 450
layout(local_size_x=64) in;
layout(set=0,binding=0,std430) buffer Result {uvec4 values[];};
layout(set=0,binding=1,std430) readonly buffer Input {uvec4 operands[];};
void main(){uint i=gl_GlobalInvocationID.x;if(i>=1026u)return;
vec4 old=uintBitsToFloat(operands[4*i]);
'''
    with tempfile.TemporaryDirectory() as d:
        root=Path(d);inputs=root/'input.be32';result=root/'out.be32'
        inputs.write_bytes(b''.join(struct.pack('>16I',*row,*(MARK for _ in range(12))) for row in src))
        identity=build(base+'values[i]=floatBitsToUint(old);}',"comp",root,cc,validator)
        device,_=call([worker,identity,result,inputs])
        assert result.read_bytes()==b''.join(struct.pack('>4I',*row) for row in src)
        shader=build(base+'precise vec2 sum=old.wz+vec2(-0.5);old.zw=sum;values[i]=floatBitsToUint(old);}',"comp",root,cc,validator)
        words=struct.unpack('<'+'I'*(shader.stat().st_size//4),shader.read_bytes())
        pos=5;adds=set();precise=set()
        while pos<len(words):
            n,op=words[pos]>>16,words[pos]&65535
            assert n and pos+n<=len(words)
            if op==129:adds.add(words[pos+2]) # OpFAdd
            if op==71 and n>=3 and words[pos+2]==42:precise.add(words[pos+1])
            pos+=n
        assert adds and adds<=precise
        device2,_=call([worker,shader,result,inputs])
        assert device==device2
        assert result.read_bytes()==b''.join(struct.pack('>4I',*row) for row in out)
        print(device.decode().strip())
        print("Isolated actual eighth ADD Vulkan CPU diagnostic: 4104/4104 uploaded source words; 2052/2052 updated R1.zw and 2052/2052 inherited R1.xy exact against mathematical model; validated precise OpFAdd")
        print("No Vulkan full-prefix execution or physical RSX accuracy claimed")

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("--elf",type=Path);parser.add_argument("--vulkan",nargs=3,metavar=("RAW_WORKER","GLSLANG","SPIRV_VAL"));args=parser.parse_args()
    raw=original(args.elf) if args.elf else owned_fixture()
    controls(raw)
    if args.vulkan:vulkan_refs(raw,args.vulkan)
    if args.elf:assert hashlib.sha256(args.elf.read_bytes()).hexdigest()==ELF_SHA
    print("Actual pinned public ELF verified" if args.elf else "Owned canonical fixture verified")
if __name__=="__main__":main()
