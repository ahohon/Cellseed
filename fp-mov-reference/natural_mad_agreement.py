"""Explicit natural fifth MAD, admitted only if two IEEE binary32 models agree.

Prior uncalibrated SIN taint is sticky; this does not assert PS3 rounding.
"""
from dataclasses import dataclass
from fractions import Fraction
import math
from struct import pack,unpack
from fp import _instruction,Unsupported
from natural_prefix import PrefixStep
from natural_sin_prefix import TAINT,ExperimentalSinPrefix,ExperimentalSinObservation,decode_experimental_sin_prefix,NEXT_LITERAL

NEXT_MUL=(0x02001802,0x1c9d5400,0x00008002,0x0001c800)
NEXT_MUL_LITERAL=(0x3d4ccccd,0x3c23d70a,0x00000000,0x00000000)
MAD_AGREEMENT_QUALITY=TAINT+"|IEEE_BINARY32_MAD_AGREEMENT"

def word_value(word):
    return unpack(">f",pack(">I",word))[0]

def round_binary32_word(value):
    """Integer nearest-even rounding, finite normal or +0 bounded profile."""
    value=Fraction(value)
    if not value:return 0
    sign=0x80000000 if value<0 else 0
    n,d=abs(value).numerator,value.denominator
    e=n.bit_length()-d.bit_length()
    below=n<(d<<e) if e>=0 else (n<<(-e))<d
    if below:e-=1
    shift=23-e
    if shift>=0:n<<=shift
    else:d<<=-shift
    q,r=divmod(n,d)
    if 2*r>d or (2*r==d and q&1):q+=1
    if q==1<<24:q>>=1;e+=1
    if not -126<=e<=127 or not (1<<23)<=q<(1<<24):
        raise Unsupported("MAD agreement result outside bounded normal binary32")
    return sign|((e+127)<<23)|(q-(1<<23))

def fifth_mad_models(x,coefficient_word):
    """Independent possible IEEE full-float models; no hardware selection."""
    if coefficient_word not in NEXT_LITERAL[:2]:
        raise Unsupported("unrecognized actual fifth MAD coefficient")
    scale=720 if coefficient_word==NEXT_LITERAL[0] else 480
    if x is None or not math.isfinite(x) or (x==0 and math.copysign(1,x)<0):
        raise Unsupported("actual fifth MAD coordinate outside finite +0 domain")
    a=Fraction(x);u=a/scale
    if not 0<=u<=1 or (u*256).denominator!=1:
        raise Unsupported("actual fifth MAD coordinate outside tested Q8 scale")
    product=a*Fraction(word_value(coefficient_word))
    c=Fraction(word_value(NEXT_LITERAL[2]))
    fused=round_binary32_word(product+c)
    unfused=round_binary32_word(Fraction(word_value(round_binary32_word(product)))+c)
    return fused,unfused

@dataclass(frozen=True)
class AgreementMadPrefix:
    previous: ExperimentalSinPrefix

    def execute(self,tex_xy):
        prev=self.previous.execute(tex_xy)
        old=prev.steps[-1].bank
        models=tuple(fifth_mad_models(v,w) for v,w in zip(old[0][:2],NEXT_LITERAL[:2]))
        if any(fused!=unfused for fused,unfused in models):
            raise Unsupported("actual fifth MAD fused/unfused binary32 models diverge")
        r1=tuple(word_value(fused) for fused,_ in models)+(None,None)
        step=PrefixStep(0x70,0x90,0x04,(old[0],r1,*old[2:]),(7,3,0,0))
        return ExperimentalSinObservation(prev.steps+(step,),5,3,
                prev.step_quality+(MAD_AGREEMENT_QUALITY,),TAINT,0x90,0x02,
                "unsupported next MUL non-Q8 literal and tainted SIN source")

    def glsl_statements(self,step,mode="production"):
        if step!=5:
            if mode!="production":raise Unsupported("MAD mode applies only to fifth step")
            return self.previous.glsl_statements(step)
        a,b=(repr(word_value(w)) for w in NEXT_LITERAL[:2])
        rhs=f"vec2({a},{b})"
        c="vec2(-0.5)"
        # Do not let host optimization collapse the actual separate
        # coordinate MUL and this later MAD into a reciprocal-scale shortcut.
        # The unqualified host expression was observed to change admitted
        # words; explicitly retain precision across the row boundary.
        if mode=="production":row=f"precise vec2 fifth_result=r0.xy*{rhs}+{c};r1.xy=fifth_result;"
        elif mode=="explicit_fma":row=f"precise vec2 fifth_result=fma(r0.xy,{rhs},{c});r1.xy=fifth_result;"
        elif mode=="precise_unfused":
            row=f"precise vec2 p=r0.xy*{rhs};precise vec2 s=p+{c};r1.xy=s;"
        else:raise Unsupported("unknown fifth MAD diagnostic mode")
        strict=self.previous.strict
        initial=strict.glsl_statements(2)
        initial+=f"precise vec2 prefix_xy=tex_xy*vec2({float(strict.mul_width)!r},{float(strict.mul_height)!r});r0.xy=prefix_xy;"
        initial+="r0.z=sin(r0.z);"
        return initial+row

def decode_agreement_mad_prefix(ucode):
    previous=decode_experimental_sin_prefix(ucode)
    if (previous.strict.mul_width,previous.strict.mul_height)!=(720,480):
        raise Unsupported("fifth MAD agreement limited to actual 720/480 scales")
    if len(ucode)<0xb0 or _instruction(ucode[0x90:0xa0])!=NEXT_MUL or _instruction(ucode[0xa0:0xb0])!=NEXT_MUL_LITERAL:
        raise Unsupported("fifth MAD agreement missing actual unsupported MUL boundary/literal")
    return AgreementMadPrefix(previous)
