"""Experimental actual eighth ADD, preserving half projection and SIN taint."""
from dataclasses import dataclass
from fractions import Fraction
from hashlib import sha256
from fp import _instruction, _swizzle, Unsupported
from natural_sin_prefix import TAINT, ExperimentalSinObservation
from natural_mad_agreement import round_binary32_word, word_value
from natural_half_mul import HalfMulPrefix, decode_half_mul_prefix, NEXT_ADD, NEXT_ADD_LITERAL

PREFIX240_SHA="5182dde4c9150fe346a52a63828db55994eb3dcf4531f5cc407cd6f95c526eab"
NEXT_MAD=(0x04001000,0x1c9d5404,0x00000002,0x0000aa02)
NEXT_MAD_LITERAL=(0x41100000,0x40a00000,0,0)
QUALITY=TAINT+"|IEEE_BINARY32_ADD_OF_ANALYTIC_MODEL"

def eighth_add(source, coefficient):
    if source not in (word_value(0xbca57e6b),word_value(0xbb846522)):
        raise Unsupported("eighth ADD requires original sixth modeled source words")
    if coefficient!=NEXT_ADD_LITERAL[0]:
        raise Unsupported("eighth ADD requires actual -0.5 coefficient bits")
    result=round_binary32_word(Fraction(source)+Fraction(word_value(coefficient)))
    return word_value(result)

@dataclass(frozen=True)
class TaintedAddStep:
    offset: int
    next_offset: int
    opcode: int
    full_r0_r1: tuple
    full_defined_masks: tuple
    uninterpreted_full_regs: tuple
    half_register: int
    half_words: tuple
    half_defined_mask: int
    conversion_bounds: tuple

@dataclass(frozen=True)
class TaintedAddPrefix:
    previous: HalfMulPrefix

    def execute(self,tex_xy):
        prev=self.previous.execute(tex_xy)
        old=prev.steps[-1]
        r0,r1=old.full_r0_r1
        # Both swapped active source lanes are snapshotted before writing.
        z=eighth_add(r1[3],NEXT_ADD_LITERAL[0])
        w=eighth_add(r1[2],NEXT_ADD_LITERAL[0])
        step=TaintedAddStep(0xd0,0xf0,3,(r0,(*r1[:2],z,w)),
             old.full_defined_masks,old.uninterpreted_full_regs,
             old.half_register,old.half_words,old.half_defined_mask,old.conversion_bounds)
        return ExperimentalSinObservation(prev.steps+(step,),8,3,
                prev.step_quality+(QUALITY,),TAINT,0xf0,4,
                "unsupported next actual MAD over analytic-derived source")

def decode_tainted_add_prefix(ucode):
    prev=decode_half_mul_prefix(ucode)
    if sha256(ucode[:0xf0]).hexdigest()!=PREFIX240_SHA:
        raise Unsupported("eighth ADD restricted to exact actual preceding prefix")
    if (len(ucode)<0x110 or _instruction(ucode[0xf0:0x100])!=NEXT_MAD
            or _instruction(ucode[0x100:0x110])!=NEXT_MAD_LITERAL):
        raise Unsupported("eighth ADD missing next actual MAD boundary/literal")
    w,x,y,z=NEXT_ADD
    if ((w>>1)&63,(w>>7)&1,(w>>9)&15,(w>>22)&3,x&3,(x>>2)&63,
        (x>>8)&1,_swizzle(x)[2:],y&3,_swizzle(y)[2:])!=(1,0,12,0,0,1,0,(3,2),2,(0,0)):
        raise Unsupported("unexpected actual eighth ADD liveness")
    return TaintedAddPrefix(prev)
