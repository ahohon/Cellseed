"""Independent exact dyadic arithmetic and liveness for experimental sixth actual MUL."""
import argparse
from fractions import Fraction
import hashlib
from itertools import product
from pathlib import Path
from fixtures import inst_words
from fp import Unsupported
from natural_prefix import decode_natural_prefix
from natural_sin_prefix import TAINT, decode_experimental_sin_prefix
from natural_mad_agreement import decode_agreement_mad_prefix
from natural_tainted_mul import decode_tainted_mul_prefix, sixth_mul, QUALITY
from test_agreement_mad_prefix import original, owned, reference_models, ref_round, val
from test_experimental_sin_prefix import taylor_bracket, certified_word, reject
from test_natural_prefix import bits, ELF_SHA

FULL_SHA = "b1d5210f354981908a7b908c7611ec0d228c64816824874e504943d4fb38fbe0"
NEXT_SHA = ("5d5b99e569b61ebd2e960f2e0f4777e19a281b73f7e0ad82dd4890d8a96edd4a",
            "654c7e8d2c2dc46ad563d81928d75081b22ab4ad44a561727742e528534d9f6e")
EXPECTED = (0xbca57e6b, 0xbb846522)

def owned_fixture():
    return (owned()+inst_words(0x02000688,0x1c9dc804,0x00015c02,0x0001c800)
            +inst_words(0,0,0x3fc00000,0x3f800000))

def controls(raw):
    assert hashlib.sha256(raw[:0xd0]).hexdigest() == FULL_SHA
    assert tuple(hashlib.sha256(raw[p:p+16]).hexdigest() for p in (0xb0,0xc0)) == NEXT_SHA
    lo, hi = taylor_bracket(31)
    sine = certified_word(lo, hi)
    assert sine == 0xbecede06
    coefficients = tuple(Fraction(val(w)) for w in (0x3d4ccccd,0x3c23d70a))
    exact = tuple(Fraction(val(sine))*c for c in coefficients)
    rounded = tuple(ref_round(v) for v in exact)
    assert rounded == EXPECTED
    # Independent mathematical bound for the modeled MUL relative to
    # real-valued mathematical sine times the exact literal coefficient.
    bounds = tuple(max(abs(Fraction(val(w))-lo*c),abs(Fraction(val(w))-hi*c))
                   for w,c in zip(rounded,coefficients))
    assert all(0<b<Fraction(1,2**29) for b in bounds)
    p=decode_tainted_mul_prefix(raw)
    prev=decode_agreement_mad_prefix(raw)
    strict=decode_natural_prefix(raw)
    sin_profile=decode_experimental_sin_prefix(raw)
    refs=[[reference_models(i,a) for i in range(257)] for a in range(2)]
    accept=refuse=0
    for i,j in product(range(257),repeat=2):
        uv=(i/256,j/256)
        f0,u0=refs[0][i];f1,u1=refs[1][j]
        if f0!=u0 or f1!=u1:
            try: p.execute(uv)
            except Unsupported as exc: assert "fused/unfused" in str(exc)
            else: raise AssertionError("divergent fifth MAD advanced")
            refuse+=1
            continue
        before=prev.execute(uv);got=p.execute(uv);last=got.steps[-1]
        assert got.steps[:-1]==before.steps
        assert got.step_quality[:-1]==before.step_quality and got.step_quality[-1]==QUALITY
        assert (got.retired,got.verified_prefix,got.sticky_taint,got.stop_offset,got.stop_opcode)==(6,3,TAINT,0xb0,2)
        assert (last.offset,last.next_offset,last.opcode,last.defined_masks)==(0x90,0xb0,2,(7,15,0,0))
        assert last.bank[0]==before.steps[-1].bank[0] and last.bank[2:]==before.steps[-1].bank[2:]
        assert last.bank[0][3] is None
        assert tuple(bits(x) for x in last.bank[1])==(f0,f1,*EXPECTED)
        accept+=1
    assert (accept,refuse)==(8000,58049)
    for off in range(0xd0):
        for bit in range(8):
            mutant=bytearray(raw[:0xd0]);mutant[off]^=1<<bit
            reject(lambda:decode_tainted_mul_prefix(mutant))
    for n in range(0xd0):
        reject(lambda:decode_tainted_mul_prefix(raw[:n]))
    for bad in (None,float("nan"),float("inf"),-0.,0.,val(sine-1),val(sine+1)):
        reject(lambda:sixth_mul(bad,0x3d4ccccd))
    for bad in (0,0xbf800000,0x3d4ccccc,0x3d4cccce):
        reject(lambda:sixth_mul(val(sine),bad))
    # Earlier observer stops unchanged, on both admitted and divergent paths.
    for uv in ((0.,0.),(.25,.75),(.5,.5),(1.,1.)):
        assert strict.execute(uv).retired==3 and strict.execute(uv).stop_offset==0x60
        assert sin_profile.execute(uv).retired==4 and sin_profile.execute(uv).stop_offset==0x70
    print(f"66049 exhaustive inputs: {accept} sixth MUL modeled (16000 new words), {refuse} prior fifth MAD refusals; earlier exact prefix3 and taint preserved")
    print(f"Independent midpoint-cell proof R1.z/w 0x{rounded[0]:08x}/0x{rounded[1]:08x}; analytic mathematical error bounds {float(bounds[0]):.12g}, {float(bounds[1]):.12g}; NOT PS3 calibration")
    print("1664 single-bit mutations and 208 truncations refused; exact original next half-register MUL +0xb0 remains unsupported")

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf",type=Path);args=parser.parse_args()
    raw=original(args.elf) if args.elf else owned_fixture()
    controls(raw)
    if args.elf: assert hashlib.sha256(args.elf.read_bytes()).hexdigest()==ELF_SHA
    print("Actual public ELF verified" if args.elf else "Owned canonical fixture verified")
if __name__=="__main__":main()
