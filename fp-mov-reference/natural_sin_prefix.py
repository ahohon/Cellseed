"""Explicit opt-in analytic host SIN experiment; never an exact PS3 result."""
from dataclasses import dataclass
import math
from struct import pack,unpack
from fp import _instruction,Unsupported
from natural_prefix import decode_natural_prefix,NaturalPrefix,PrefixStep

TAINT="UNCALIBRATED_ANALYTIC_SIN"
NEXT_MAD=(0x04000602,0x1c9dc800,0x00000802,0x00015402)
NEXT_LITERAL=(0x3ab60b61,0x3b088889,0xbf000000,0x00000000)

def host_analytic_sin(angle):
    """Integer radians 0..32 only; host mathematical model, not RSX calibration."""
    if (angle is None or not math.isfinite(angle) or not 0<=angle<=32 or
            angle!=int(angle) or (angle==0 and math.copysign(1,angle)<0)):
        raise Unsupported("experimental analytic SIN requires integer radians [0,32]")
    return unpack(">f",pack(">f",math.sin(angle)))[0]

@dataclass(frozen=True)
class ExperimentalSinObservation:
    steps: tuple
    retired: int
    verified_prefix: int
    step_quality: tuple
    sticky_taint: str
    stop_offset: int
    stop_opcode: int
    stop_reason: str

@dataclass(frozen=True)
class ExperimentalSinPrefix:
    strict: NaturalPrefix

    def execute(self,tex_xy):
        prev=self.strict.execute(tex_xy)
        old=prev.steps[-1].bank
        z=host_analytic_sin(old[0][2])
        r0=(old[0][0],old[0][1],z,old[0][3])
        step=PrefixStep(0x60,0x70,0x23,(r0,*old[1:]),(7,0,0,0))
        # Never upgrades the verified exact prefix or clears taint, even
        # if a particular host analytic angle happens to round exactly.
        return ExperimentalSinObservation(prev.steps+(step,),4,3,
                ("EXACT","EXACT","EXACT",TAINT),TAINT,0x70,0x04,
                "unsupported next MAD non-Q8 literal profile")

    def glsl_statements(self,step):
        """Isolated diagnostic analytic GLSL, not calibrated for RSX."""
        if step==4:return self.strict.glsl_statements(3)+"r0.z=sin(r0.z);"
        return self.strict.glsl_statements(step)

def decode_experimental_sin_prefix(ucode):
    """Must be explicitly selected; strict decoder and exact SIN stop unchanged."""
    strict=decode_natural_prefix(ucode)
    if len(ucode)<0x90:
        raise Unsupported("experimental prefix missing actual next MAD boundary/literal")
    if _instruction(ucode[0x70:0x80])!=NEXT_MAD or _instruction(ucode[0x80:0x90])!=NEXT_LITERAL:
        raise Unsupported("experimental prefix unexpected next MAD boundary/literal")
    # Next actual multiply coefficients are not Q8; do not infer a
    # broader arithmetic profile or silently advance.
    return ExperimentalSinPrefix(strict)
