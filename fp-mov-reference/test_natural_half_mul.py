"""Independent exact interval checks for actual seventh half-register MUL."""
import argparse
from fractions import Fraction
import hashlib
from itertools import product
from pathlib import Path
from struct import pack,unpack
from fixtures import inst_words
from fp import Unsupported
from natural_sin_prefix import TAINT
from natural_tainted_mul import decode_tainted_mul_prefix
from natural_half_mul import decode_half_mul_prefix,half_models,QUALITY
from test_agreement_mad_prefix import original,reference_models,val
from test_tainted_mul_prefix import owned_fixture
from test_experimental_sin_prefix import reject
from test_natural_prefix import ELF_SHA

PREFIX240_SHA="5182dde4c9150fe346a52a63828db55994eb3dcf4531f5cc407cd6f95c526eab"
NEXT_SHA=("8671b02ffb2f63bbab5f3b7bf2bca0def2ee0a9ece4388571fbafe5ec1aaa51b",
          "5ad3b50e82c634f0579130ad44fc075c6e02400cdc3e70f470e46651661c5eda")

def half_val(w):return Fraction(unpack(">e",pack(">H",w))[0])
def independent(v):
    v=Fraction(v)
    # Host candidate selected independently, then prove exact integer-rational
    # neighboring half interval, midpoint and round-to-zero choice.
    w=unpack(">H",pack(">e",float(v)))[0];fv=half_val(w)
    lo=(half_val(w+(1 if w>>15 else -1))+fv)/2
    hi=(half_val(w+(-1 if w>>15 else 1))+fv)/2
    assert lo<=v<=hi
    if v in (lo,hi):assert not w&1
    if fv==v:t=w;bound=(w,w)
    elif abs(fv)<abs(v):
        t=w;bound=(w,w+1)
    else:t=w-1;bound=(w-1,w)
    assert abs(half_val(bound[0]))<=abs(v)<=abs(half_val(bound[1]))
    assert bound[1]-bound[0]<=1
    return w,t,bound

def owned():
    return (owned_fixture()+inst_words(0x03001802,0x1c9d7404,2,0x0001c800)
            +inst_words(0xbf000000,0,0,0))

def controls(raw):
    assert hashlib.sha256(raw[:0xf0]).hexdigest()==PREFIX240_SHA
    assert tuple(hashlib.sha256(raw[p:p+16]).hexdigest() for p in (0xd0,0xe0))==NEXT_SHA
    prev=decode_tainted_mul_prefix(raw);p=decode_half_mul_prefix(raw)
    refs=[[reference_models(i,a) for i in range(257)] for a in range(2)]
    models=[{},{}]
    for axis,i in product(range(2),range(257)):
        f,u=refs[axis][i]
        if f!=u:continue
        v=Fraction(val(f));c=Fraction(3,2) if axis==0 else Fraction(1)
        src=independent(v);dst=independent(v*c)
        assert half_models(v)==src and half_models(v*c)==dst
        assert dst[0]==dst[1]
        for mode in range(2):
            # Half-source first vs full source then half destination.
            assert independent(half_val(src[mode])*c)[mode]==dst[mode]
        models[axis][i]=dst
    assert tuple(map(len,models))==(80,100)
    assert tuple(sum(x[2][0]==x[2][1] for x in d.values()) for d in models)==(80,64)
    admit=refuse=exact_words=bounded_inexact=0
    for i,j in product(range(257),repeat=2):
        uv=(i/256,j/256)
        if i not in models[0] or j not in models[1]:
            try:p.execute(uv)
            except Unsupported as exc:assert "fused/unfused" in str(exc)
            else:raise AssertionError("divergent fifth advanced")
            refuse+=1;continue
        prior=prev.execute(uv);got=p.execute(uv);last=got.steps[-1]
        assert got.steps[:-1]==prior.steps and got.step_quality[:-1]==prior.step_quality
        assert got.step_quality[-1]==QUALITY
        assert (got.retired,got.verified_prefix,got.sticky_taint,got.stop_offset,got.stop_opcode)==(7,3,TAINT,0xd0,3)
        assert (last.offset,last.next_offset,last.opcode)==(0xb0,0xd0,2)
        assert last.full_r0_r1==prior.steps[-1].bank[:2]
        assert last.full_defined_masks==(7,15) and last.uninterpreted_full_regs==(2,3)
        assert (last.half_register,last.half_defined_mask)==(4,3)
        mx,my=models[0][i],models[1][j]
        assert last.half_words==(mx[0],my[0],None,None)
        assert last.conversion_bounds==(mx[2],my[2])
        for a,b in last.conversion_bounds:
            if a==b:exact_words+=1
            else:bounded_inexact+=1
        admit+=1
    assert (admit,refuse,exact_words,bounded_inexact)==(8000,58049,13120,2880)
    # Midpoint ties, adjacent words and negative mirrors independent controls.
    for sign,offset in product((-1,1),range(32)):
        v=sign*(Fraction(1,4)+Fraction(2*offset+1,2**13))
        for delta in (0,Fraction(1,2**25),-Fraction(1,2**25)):
            assert half_models(v+delta)==independent(v+delta)
    for off,bit in product(range(0xf0),range(8)):
        mutation=bytearray(raw[:0xf0]);mutation[off]^=1<<bit
        reject(lambda:decode_half_mul_prefix(mutation))
    for n in range(0xf0):reject(lambda:decode_half_mul_prefix(raw[:n]))
    for b in (0,Fraction(1,16),Fraction(9,8)):reject(lambda:half_models(b))
    print("Actual seventh H4.xy MUL: 8000/66049 admitted, 58049 previous fifth-MAD refusals; 16000 binary16 RNE/RTZ agreement-model words")
    print("13120 exactly representable words, 2880 nonexact words with explicit adjacent-half bounds; source-half-first and result-half-only models agree")
    print("192 independent midpoint/tie/adjacent checks, 1920 single-bit mutations and 240 truncations refused; exact prefix3 and taint retained")
    print("R0/R1 inherited, H4.zw undefined, R2/R3 interpretation withheld (no alias inference); naturally stops at actual ADD +0xd0")

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("--elf",type=Path);args=parser.parse_args()
    raw=original(args.elf) if args.elf else owned()
    controls(raw)
    if args.elf:assert hashlib.sha256(args.elf.read_bytes()).hexdigest()==ELF_SHA
    print("Actual pinned public ELF verified" if args.elf else "Owned canonical fixture verified")
if __name__=="__main__":main()
