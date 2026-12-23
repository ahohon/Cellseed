"""Narrow natural-start fragment prefix, with actual literal slots and unsupported SIN boundary.

This observer does not bind as a complete shader or a live renderer.  Undefined
register lanes are represented by None; no synthetic producer is installed.
"""
from dataclasses import dataclass
import math
from struct import pack,unpack
from fp import _instruction,Unsupported

# Exact canonical fields admitted by this natural-start profile. Each
# of the first three instruction rows has one adjacent literal slot.
MOV=(0x01000200,0x1c9c0002,0x0001c800,0x0001c800) # R0.x = literal.x
MAD=(0x04000800,0x1c9c0000,0x00000002,0x0000aa02) # R0.z = R0.x*literal.x+literal.y
MUL=(0x02008600,0x1c9dc801,0x00000802,0x3fe1c800) # R0.xy = TEX0.xy*literal.xy
SIN=(0x23000800,0x1c9d5400,0x0001c800,0x0001c800) # R0.z = sin(R0.z); unsupported
MAX_UCODE=64*1024

def _q8(value,low,high,label):
    if (value is None or not math.isfinite(value) or not low<=value<=high or
            value*256!=int(value*256) or (value==0 and math.copysign(1,value)<0)):
        raise Unsupported(f"{label} outside bounded exact Q8 [{low},{high}]")
    return int(value*256)

def _literal(slot,used,label):
    words=_instruction(slot)
    # This profile admits only +0 padding; never infer inactive values.
    if any(w!=0 for w in words[used:]):
        raise Unsupported(f"{label} inactive literal words outside canonical +0")
    return tuple(unpack(">f",pack(">I",w))[0] for w in words[:used])

@dataclass(frozen=True)
class PrefixStep:
    offset: int
    next_offset: int
    opcode: int
    bank: tuple
    # Four observed R0..R3 masks; no other registers written by prefix.
    defined_masks: tuple

@dataclass(frozen=True)
class PrefixObservation:
    steps: tuple
    retired: int
    stop_offset: int
    stop_opcode: int
    stop_reason: str

@dataclass(frozen=True)
class NaturalPrefix:
    mov_q8: int
    mad_factor_q8: int
    mad_add_q8: int
    mul_width: int
    mul_height: int

    def execute(self,tex_xy):
        if len(tex_xy)!=2:raise Unsupported("natural prefix requires exactly TEX0.xy")
        u,v=(_q8(x,0,1,"TEX0 component") for x in tex_xy)
        undefined=(None,)*4
        def step(offset,next_offset,opcode,register,mask):
            assert all((value is not None)==bool(mask&(1<<i)) for i,value in enumerate(register))
            return PrefixStep(offset,next_offset,opcode,(register,undefined,undefined,undefined),(mask,0,0,0))
        # Start from completely undefined R0. First actual literal MOV.
        x=self.mov_q8/256
        first=step(0,0x20,1,(x,None,None,None),1)
        # Exact MAD Q16 numerator <=512*512 + 256*8192 <2^22.
        # Both fused and unfused binary32 evaluation equal the dyadic.
        z=(self.mov_q8*self.mad_factor_q8+256*self.mad_add_q8)/65536
        second=step(0x20,0x40,4,(x,None,z,None),5)
        # Exact TEX0 Q8 times bounded integers; preserve z, leave w undefined.
        third=step(0x40,0x60,2,(u*self.mul_width/256,v*self.mul_height/256,z,None),7)
        return PrefixObservation((first,second,third),3,0x60,0x23,"unsupported SIN")

    def glsl_statements(self,step):
        """Diagnostic translation of defined rows only; not a full shader."""
        if step not in (1,2,3):raise Unsupported("natural prefix step outside 1..3")
        a=repr(self.mov_q8/256);b=repr(self.mad_factor_q8/256);c=repr(self.mad_add_q8/256)
        x=repr(float(self.mul_width));y=repr(float(self.mul_height))
        rows=(f"r0.x={a};",f"r0.z=r0.x*{b}+{c};",f"r0.xy=tex_xy*vec2({x},{y});")
        return "".join(rows[:step])

def decode_natural_prefix(ucode):
    """Decode 3 real rows and stop at the canonical fourth SIN. No implicit init."""
    if not 112<=len(ucode)<=MAX_UCODE:
        raise Unsupported("natural prefix truncated or capture outside bounded size")
    # The original rows are unchanged. Only the exact canonical source,
    # mask, destination and modifier fields are admitted by this narrow profile.
    for offset,expected in ((0,MOV),(0x20,MAD),(0x40,MUL),(0x60,SIN)):
        if _instruction(ucode[offset:offset+16])!=expected:
            raise Unsupported(f"natural prefix unsupported encoding at ucode+0x{offset:x}")
    a,=_literal(ucode[0x10:0x20],1,"MOV")
    b,c=_literal(ucode[0x30:0x40],2,"MAD")
    width,height=_literal(ucode[0x50:0x60],2,"MUL")
    mov=_q8(a,-2,2,"MOV literal")
    factor=_q8(b,-2,2,"MAD multiplier literal")
    addend=_q8(c,-32,32,"MAD addend literal")
    for value in (width,height):
        if (not math.isfinite(value) or not 0<=value<=1024 or
                value!=int(value) or (value==0 and math.copysign(1,value)<0)):
            raise Unsupported("MUL literal outside bounded nonnegative integer domain")
    return NaturalPrefix(mov,factor,addend,int(width),int(height))
