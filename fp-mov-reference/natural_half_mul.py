"""Experimental actual H4.xy MUL; no physical RSX half-rounding selection."""
from dataclasses import dataclass
from fractions import Fraction
from hashlib import sha256
from struct import pack, unpack
from fp import _instruction, _swizzle, Unsupported
from natural_sin_prefix import TAINT, ExperimentalSinObservation
from natural_tainted_mul import (
    TaintedMulPrefix, decode_tainted_mul_prefix, NEXT_HALF_MUL, NEXT_HALF_LITERAL
)
from natural_mad_agreement import word_value

PREFIX208_SHA = "b1d5210f354981908a7b908c7611ec0d228c64816824874e504943d4fb38fbe0"
NEXT_ADD = (0x03001802,0x1c9d7404,0x00000002,0x0001c800)
NEXT_ADD_LITERAL = (0xbf000000,0,0,0)
QUALITY = TAINT + "|IEEE_BINARY16_RNE_RTZ_AGREEMENT_MODEL"

def half_value(w):
    return unpack(">e", pack(">H", w))[0]

def half_models(value):
    """Integer floor-magnitude quantization on bounded nonzero normal inputs.

    Returns RNE, RTZ and the two bounding binary16 words (magnitude order).
    Never selects the actual hardware conversion rule.
    """
    value = Fraction(value)
    if not Fraction(1,8) <= abs(value) <= 1:
        raise Unsupported("half MUL outside bounded finite normal domain")
    sign = 0x8000 if value<0 else 0
    n,d=abs(value).numerator,abs(value).denominator
    e=n.bit_length()-d.bit_length()
    if (n<(d<<e) if e>=0 else (n<<-e)<d):e-=1
    n <<= 10-e
    q,r=divmod(n,d)
    trunc=(e+15)*1024+q-1024
    near=trunc+int(2*r>d or (2*r==d and q&1))
    return sign|near,sign|trunc,(sign|trunc,sign|(trunc+int(bool(r))))

@dataclass(frozen=True)
class HalfMulStep:
    offset: int
    next_offset: int
    opcode: int
    # Deliberately only expose the inherited live full register pair.
    # No R2/H4 alias interpretation or later full-register read permitted.
    full_r0_r1: tuple
    full_defined_masks: tuple
    uninterpreted_full_regs: tuple
    half_register: int
    half_words: tuple
    half_defined_mask: int
    conversion_bounds: tuple

@dataclass(frozen=True)
class HalfMulPrefix:
    previous: TaintedMulPrefix

    def execute(self, tex_xy):
        prev=self.previous.execute(tex_xy)
        old=prev.steps[-1].bank
        x,y=map(Fraction,old[1][:2])
        # Domain facts: x and 1.5*x are exactly half-representable.
        # y*1.0 equals y, so source conversion first vs destination
        # conversion only gives the same modeled result for either rule.
        xr,xt,xb=half_models(x);xmr,xmt,xmb=half_models(x*Fraction(3,2))
        yr,yt,yb=half_models(y)
        if xb[0]!=xb[1] or xmb[0]!=xmb[1] or xmr!=xmt or yr!=yt:
            raise Unsupported("actual half MUL outside agreement model")
        step=HalfMulStep(0xb0,0xd0,2,old[:2],(7,15),(2,3),4,
                         (xmr,yr,None,None),3,(xmb,yb))
        return ExperimentalSinObservation(prev.steps+(step,),7,3,
                prev.step_quality+(QUALITY,),TAINT,0xd0,3,
                "unsupported next actual ADD; half/full alias interpretation not implemented")

def decode_half_mul_prefix(ucode):
    prev=decode_tainted_mul_prefix(ucode)
    if sha256(ucode[:0xd0]).hexdigest()!=PREFIX208_SHA:
        raise Unsupported("half MUL restricted to exact actual preceding prefix")
    if (len(ucode)<0xf0 or _instruction(ucode[0xd0:0xe0])!=NEXT_ADD
            or _instruction(ucode[0xe0:0xf0])!=NEXT_ADD_LITERAL):
        raise Unsupported("half MUL missing next actual ADD boundary/literal")
    w,x,y,z=NEXT_HALF_MUL
    if ((w>>1)&63,(w>>7)&1,(w>>9)&15,(w>>22)&3,x&3,(x>>2)&63,
        (x>>8)&1,_swizzle(x)[:2],y&3,_swizzle(y)[:2])!=(4,1,3,0,0,1,0,(0,1),2,(2,3)):
        raise Unsupported("unexpected actual half MUL liveness")
    if tuple(word_value(v) for v in NEXT_HALF_LITERAL[2:])!=(1.5,1.0):
        raise Unsupported("unexpected half MUL coefficients")
    return HalfMulPrefix(prev)
