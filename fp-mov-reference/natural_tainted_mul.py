"""Actual sixth MUL, an explicit bounded IEEE binary32 analytic-SIN experiment.

Never calibrates physical RSX, advances strict verification, or admits a
divergent fifth MAD. Only the exact original prefix and next row are admitted.
"""
from dataclasses import dataclass
from fractions import Fraction
from hashlib import sha256
from fp import _instruction, _swizzle, Unsupported
from natural_prefix import PrefixStep
from natural_sin_prefix import TAINT, ExperimentalSinObservation
from natural_mad_agreement import (
    AgreementMadPrefix, decode_agreement_mad_prefix, NEXT_MUL,
    NEXT_MUL_LITERAL, round_binary32_word, word_value,
)

NEXT_HALF_MUL = (0x02000688, 0x1c9dc804, 0x00015c02, 0x0001c800)
NEXT_HALF_LITERAL = (0, 0, 0x3fc00000, 0x3f800000)
PREFIX176_SHA = "a66a5dc12557868e87b28af15a4cc5421dcdccaa63141d831740af64c40609e0"
QUALITY = TAINT + "|IEEE_BINARY32_MUL_OF_ANALYTIC_MODEL"

def sixth_mul(source, coefficient):
    # The source is not an RSX measurement. Refuse any host analytic
    # discrepancy rather than silently switching the mathematical profile.
    if source is None or source != word_value(0xbecede06):
        raise Unsupported("sixth MUL requires the certified host analytic sin(31) word")
    if coefficient not in NEXT_MUL_LITERAL[:2]:
        raise Unsupported("sixth MUL requires actual coefficient bits")
    result = round_binary32_word(Fraction(source) * Fraction(word_value(coefficient)))
    return word_value(result)

@dataclass(frozen=True)
class TaintedMulPrefix:
    previous: AgreementMadPrefix

    def execute(self, tex_xy):
        prev = self.previous.execute(tex_xy)
        old = prev.steps[-1].bank
        # Both active destination lanes z,w read R0.z; literal swizzle
        # picks x,y. All reads are from the immutable previous snapshot.
        a = sixth_mul(old[0][2], NEXT_MUL_LITERAL[0])
        b = sixth_mul(old[0][2], NEXT_MUL_LITERAL[1])
        r1 = (*old[1][:2], a, b)
        step = PrefixStep(0x90, 0xb0, 2, (old[0], r1, *old[2:]), (7, 15, 0, 0))
        return ExperimentalSinObservation(
            prev.steps + (step,), 6, 3, prev.step_quality + (QUALITY,), TAINT,
            0xb0, 2, "unsupported actual next half-register MUL")

def decode_tainted_mul_prefix(ucode):
    previous = decode_agreement_mad_prefix(ucode)
    if sha256(ucode[:0xb0]).hexdigest() != PREFIX176_SHA:
        raise Unsupported("sixth MUL restricted to exact actual preceding prefix")
    if (len(ucode) < 0xd0 or _instruction(ucode[0xb0:0xc0]) != NEXT_HALF_MUL
            or _instruction(ucode[0xc0:0xd0]) != NEXT_HALF_LITERAL):
        raise Unsupported("sixth MUL missing actual next half MUL boundary/literal")
    w, x, y, z = NEXT_MUL
    # Explicit active-lane liveness (only z,w are written).
    if ((w >> 9) & 15, (w >> 1) & 63, x & 3, (x >> 2) & 63,
        y & 3, _swizzle(x)[2:], _swizzle(y)[2:]) != (12, 1, 0, 0, 2, (2, 2), (0, 1)):
        raise Unsupported("unexpected sixth MUL liveness")
    return TaintedMulPrefix(previous)
