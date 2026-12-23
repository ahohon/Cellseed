"""Refusal-only audit of actual ninth MAD: fused/separate candidates diverge."""
from dataclasses import dataclass
from fractions import Fraction
from hashlib import sha256
from fp import _instruction, _swizzle, Unsupported
from natural_tainted_add import TaintedAddPrefix,decode_tainted_add_prefix,NEXT_MAD,NEXT_MAD_LITERAL
from natural_mad_agreement import round_binary32_word,word_value
from natural_sin_prefix import ExperimentalSinObservation

PREFIX272_SHA="17e22fa64b29be9e685696add8e04b84fee275e89b3719a5d81d5e6396cb9609"
NEXT_MOV=(0x01000600,0x1c9dc910,0x0001c800,0x0001c800)
DIVERGENCE="actual ninth MAD fused/unfused binary32 models diverge"

def ninth_mad_models(source,mul,add):
    if source!=word_value(0xbf0108ca) or (mul,add)!=NEXT_MAD_LITERAL[:2]:
        raise Unsupported("ninth MAD restricted to original eighth modeled source and literal bits")
    product=Fraction(source)*Fraction(word_value(mul))
    c=Fraction(word_value(add))
    rounded_product=round_binary32_word(product)
    fused=round_binary32_word(product+c)
    separate=round_binary32_word(Fraction(word_value(rounded_product))+c)
    return fused,separate,rounded_product

@dataclass(frozen=True)
class NinthMadRefusal:
    before: ExperimentalSinObservation
    offset: int
    opcode: int
    mathematical_candidates: tuple
    separate_product_word: int
    reason: str

@dataclass(frozen=True)
class NinthMadAudit:
    previous: TaintedAddPrefix

    def audit(self,tex_xy):
        prev=self.previous.execute(tex_xy)
        old=prev.steps[-1].full_r0_r1
        fused,separate,prod=ninth_mad_models(old[1][2],*NEXT_MAD_LITERAL[:2])
        # These are hypothetical diagnostics, not architectural writes.
        if fused==separate:
            raise Unsupported("ninth MAD agreement outside refusal-only profile")
        return NinthMadRefusal(prev,0xf0,4,(fused,separate),prod,DIVERGENCE)

    def execute(self,tex_xy):
        # A caller cannot obtain a ninth retired observation or select a
        # model. Earlier fifth-MAD disagreements still stop naturally.
        refusal=self.audit(tex_xy)
        raise Unsupported(refusal.reason)

def decode_ninth_mad_audit(ucode):
    prev=decode_tainted_add_prefix(ucode)
    if sha256(ucode[:0x110]).hexdigest()!=PREFIX272_SHA:
        raise Unsupported("ninth MAD restricted to exact actual preceding prefix")
    if len(ucode)<0x120 or _instruction(ucode[0x110:0x120])!=NEXT_MOV:
        raise Unsupported("ninth MAD missing next actual MOV boundary")
    w,x,y,z=NEXT_MAD
    if ((w>>1)&63,(w>>7)&1,(w>>9)&15,(w>>22)&3,x&3,(x>>2)&63,
        (x>>8)&1,_swizzle(x)[3],y&3,_swizzle(y)[3],z&3,_swizzle(z)[3])!=(0,0,8,0,0,1,0,2,2,0,2,1):
        raise Unsupported("unexpected actual ninth MAD liveness")
    return NinthMadAudit(prev)
