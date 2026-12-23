"""Bounded full-float MOV, MUL, ADD, exact-grid DP3/MAD/FRC/FLR and two-FRC/MAD-FRC windows, multi-register MIN/MAX, exact-half literal MOV and texture-unit-zero TEX programs."""
from dataclasses import dataclass
import math
from struct import pack, unpack
from pathlib import Path

class Unsupported(ValueError):
    pass

def bounded(path, limit):
    with Path(path).open("rb") as f:
        data=f.read(limit+1)
    if len(data)>limit: raise Unsupported(f"input exceeds {limit} bytes")
    return data

@dataclass(frozen=True)
class Program:
    source: str
    lanes: tuple
    def evaluate(self, varying):
        """Route four values; no arithmetic or implicit alpha."""
        if len(varying)!=4: raise Unsupported("incomplete varying")
        return tuple(varying[i] for i in self.lanes)
    def glsl(self):
        sw="".join("xyzw"[i] for i in self.lanes)
        return ("#version 450\nlayout(location=0) in vec4 "+self.source+";\n"
                "layout(location=0) out vec4 target;\nvoid main(){target="+self.source+"."+sw+";}\n")

def _swizzle(word):
    return tuple((word >> (9+2*i)) & 3 for i in range(4))


def _swizzle_glsl(lanes):
    return "".join("xyzw"[i] for i in lanes)


def _float32(value):
    # Python floats are binary64. Products of two binary32 significands fit
    # exactly in binary64, then conversion rounds back to binary32.
    try:
        f = unpack(">f", pack(">f", value))[0]
    except OverflowError as error:
        raise Unsupported("FP arithmetic outside finite binary32 domain") from error
    if not math.isfinite(f):
        raise Unsupported("FP arithmetic outside finite binary32 domain")
    return f


def _multiply(register, lhs, rhs):
    return tuple(_float32(_float32(register[a]) * _float32(register[b]))
                 for a, b in zip(lhs, rhs))


def _add(register, lhs, rhs):
    return tuple(_float32(_float32(register[a]) + _float32(register[b]))
                 for a, b in zip(lhs, rhs))


def _terminal_binary(raw):
    # Only full unconditional R0.xyzw = R0.swizzle op R0.swizzle, LAST,
    # where op is MUL or ADD (opcodes 2 and 3).
    # Source1 bits 9..16 match source0; unlike source0, word2 has no
    # condition fields. Reject flow, scale, abs/neg, and undefined regs.
    w, x, y, z = _instruction(raw)
    if (w not in (0x02001e01,0x03001e01) or x & ~(255 << 9) != 0x1c9c0000 or
            y & ~(255 << 9) != 0 or z != 0x0001c800):
        raise Unsupported("expected terminal MUL or ADD R0, R0.swizzle, R0.swizzle")
    return w>>24, _swizzle(x), _swizzle(y)


@dataclass(frozen=True)
class Dot3Instruction:
    lhs: tuple
    rhs: tuple
    write_mask: int

    def execute(self, register):
        if len(register)!=4:
            raise Unsupported("incomplete DP3 register")
        def grid(lane):
            value=register[lane]
            if value is None or not math.isfinite(value) or abs(value)>2 or value*256!=int(value*256):
                raise Unsupported("DP3 requires defined finite exact 1/256-grid lanes in [-2,2]")
            return int(value*256)
        # Products and every possible intermediate sum are exact binary32
        # on this domain (absolute numerator <= 3*512^2, <2^20).
        dot=sum(grid(a)*grid(b) for a,b in zip(self.lhs[:3],self.rhs[:3]))/65536
        return tuple(dot if self.write_mask&(1<<i) else value for i,value in enumerate(register))


def decode_dp3_instruction(raw, *, end):
    """Decode canonical unconditional full-R0 DP3, including nonterminal original instructions."""
    w,x,y,z=_instruction(raw)
    mask=(w>>9)&15
    if (w & ~(15<<9) != (0x05000000 | int(end)) or not mask or
            x & ~(255<<9) != 0x1c9c0000 or y & ~(255<<9) != 0 or z!=0x0001c800):
        raise Unsupported("expected canonical full-float DP3 R0 mask, R0.swizzle, R0.swizzle")
    return Dot3Instruction(_swizzle(x),_swizzle(y),mask)


@dataclass(frozen=True)
class FrcInstruction:
    lanes: tuple
    write_mask: int

    def execute(self, register):
        if len(register)!=4:
            raise Unsupported("incomplete FRC register")
        def fraction(lane):
            value=register[lane]
            if value is None or not math.isfinite(value) or abs(value)>2 or value*256!=int(value*256):
                raise Unsupported("FRC requires defined finite exact 1/256-grid lanes in [-2,2]")
            # Integer remainder uses a positive divisor, hence [0,255].
            # This implements x-floor(x), not truncation, even for negatives.
            return (int(value*256)%256)/256
        # Snapshot all read lanes before a masked overlapping destination write.
        return tuple(fraction(self.lanes[i]) if self.write_mask&(1<<i) else value
                     for i,value in enumerate(register))

    def glsl_statement(self, name="r0"):
        active=tuple(i for i in range(4) if self.write_mask&(1<<i))
        dst=_swizzle_glsl(active)
        src=_swizzle_glsl(tuple(self.lanes[i] for i in active))
        return f"{name}.{dst}=fract({name}.{src});"

def decode_frc_instruction(raw, *, end):
    """Canonical full-float unconditional FRC R0.mask, R0.swizzle."""
    w,x,y,z=_instruction(raw)
    mask=(w>>9)&15
    if (w & ~(15<<9)!=(0x10000000|int(end)) or not mask or
            x & ~(255<<9)!=0x1c9c0000 or y!=0x0001c800 or z!=0x0001c800):
        raise Unsupported("expected canonical full-float FRC R0 mask, R0.swizzle")
    return FrcInstruction(_swizzle(x),mask)


@dataclass(frozen=True)
class MinInstruction:
    dst: int
    lhs_reg: int
    rhs_reg: int
    lhs: tuple
    rhs: tuple
    write_mask: int

    comparison_name = "MIN"
    def select(self,a,b):return a if a<=b else b

    def execute(self, bank):
        if len(bank)!=4 or any(len(r)!=4 for r in bank):
            raise Unsupported(f"incomplete {self.comparison_name} register bank")
        def normal(reg,lane):
            value=bank[reg][lane]
            if value is None or not math.isfinite(value) or _float32(value)!=value or (value!=0 and abs(value)<2**-126):
                raise Unsupported(f"{self.comparison_name} requires defined finite-normal binary32 or zero")
            return value
        result=[]
        for i in range(4):
            if self.write_mask&(1<<i):
                a,b=normal(self.lhs_reg,self.lhs[i]),normal(self.rhs_reg,self.rhs[i])
                if a==b==0 and math.copysign(1,a)!=math.copysign(1,b):
                    raise Unsupported(f"{self.comparison_name} mixed signed-zero tie outside reference domain")
                result.append(self.select(a,b))
            else:result.append(bank[self.dst][i])
        # Snapshot all active operands before replacing the destination.
        return tuple(tuple(result) if j==self.dst else tuple(r) for j,r in enumerate(bank))

    def glsl_statement(self):
        active=tuple(i for i in range(4) if self.write_mask&(1<<i))
        dst=_swizzle_glsl(active)
        lhs=_swizzle_glsl(tuple(self.lhs[i] for i in active))
        rhs=_swizzle_glsl(tuple(self.rhs[i] for i in active))
        return f"r{self.dst}.{dst}={self.comparison_name.lower()}(r{self.lhs_reg}.{lhs},r{self.rhs_reg}.{rhs});"

def decode_min_instruction(raw, *, end):
    """Canonical full-float unconditional MIN; bounded R0..R3 register bank."""
    w,x,y,z=_instruction(raw)
    mask=(w>>9)&15
    if (w & ~((15<<9)|(3<<1)) != (0x08000000|int(end)) or not mask or
            x & ~((255<<9)|(3<<2)) != 0x1c9c0000 or
            y & ~((255<<9)|(3<<2)) != 0 or z!=0x0001c800):
        raise Unsupported("expected canonical full-float MIN R0..3, two R0..3 swizzled operands")
    return MinInstruction((w>>1)&3,(x>>2)&3,(y>>2)&3,_swizzle(x),_swizzle(y),mask)

@dataclass(frozen=True)
class MaxInstruction(MinInstruction):
    comparison_name = "MAX"
    def select(self,a,b):return a if a>=b else b

def decode_max_instruction(raw, *, end):
    """Canonical full-float unconditional MAX; bounded R0..R3 bank."""
    w,x,y,z=_instruction(raw)
    mask=(w>>9)&15
    if (w & ~((15<<9)|(3<<1)) != (0x09000000|int(end)) or not mask or
            x & ~((255<<9)|(3<<2)) != 0x1c9c0000 or
            y & ~((255<<9)|(3<<2)) != 0 or z!=0x0001c800):
        raise Unsupported("expected canonical full-float MAX R0..3, two R0..3 swizzled operands")
    return MaxInstruction((w>>1)&3,(x>>2)&3,(y>>2)&3,_swizzle(x),_swizzle(y),mask)

@dataclass(frozen=True)
class RegisterFractionInstruction:
    dst: int
    src_reg: int
    lanes: tuple
    write_mask: int

    def execute(self, bank):
        if len(bank)!=4 or any(len(r)!=4 for r in bank):
            raise Unsupported("incomplete register FRC bank")
        src=bank[self.src_reg]
        result=FrcInstruction(self.lanes,self.write_mask).execute(src)
        # FrcInstruction computes from a snapshot of source; untouched lanes
        # of distinct destinations are preserved, not copied from source.
        dst=tuple(result[i] if self.write_mask&(1<<i) else bank[self.dst][i] for i in range(4))
        return tuple(dst if i==self.dst else tuple(r) for i,r in enumerate(bank))

    def glsl_statement(self):
        active=tuple(i for i in range(4) if self.write_mask&(1<<i))
        dst=_swizzle_glsl(active)
        src=_swizzle_glsl(tuple(self.lanes[i] for i in active))
        return f"r{self.dst}.{dst}=fract(r{self.src_reg}.{src});"

def decode_register_frc_instruction(raw, *, end):
    """Canonical full-float unconditional FRC R0..3, one swizzled R0..3."""
    w,x,y,z=_instruction(raw)
    mask=(w>>9)&15
    if (w & ~((15<<9)|(3<<1)) != (0x10000000|int(end)) or not mask or
            x & ~((255<<9)|(3<<2)) != 0x1c9c0000 or y!=0x0001c800 or z!=0x0001c800):
        raise Unsupported("expected canonical full-float FRC R0..3, one R0..3 swizzled operand")
    return RegisterFractionInstruction((w>>1)&3,(x>>2)&3,_swizzle(x),mask)

@dataclass(frozen=True)
class MadInstruction:
    dst: int
    a_reg: int
    b_reg: int
    c_reg: int
    a: tuple
    b: tuple
    c: tuple
    write_mask: int

    def execute(self, bank):
        if len(bank)!=4 or any(len(r)!=4 for r in bank):
            raise Unsupported("incomplete MAD register bank")
        def grid(reg,lane):
            v=bank[reg][lane]
            if (v is None or not math.isfinite(v) or abs(v)>2 or v*256!=int(v*256)
                    or (v==0 and math.copysign(1,v)<0)):
                raise Unsupported("MAD requires defined signed exact Q8 lanes in [-2,2], no -0")
            return int(v*256)
        result=list(bank[self.dst])
        for j in range(4):
            if self.write_mask&(1<<j):
                x,y,z=grid(self.a_reg,self.a[j]),grid(self.b_reg,self.b[j]),grid(self.c_reg,self.c[j])
                # Exact binary32 product and sum: numerator magnitude <=
                # 512*512 + 256*512 = 393216 (<2^19), denominator 65536.
                # Fused and unfused multiply/add coincide on this domain.
                result[j]=(x*y+256*z)/65536
        return tuple(tuple(result) if i==self.dst else tuple(r) for i,r in enumerate(bank))

    def glsl_statement(self):
        active=tuple(i for i in range(4) if self.write_mask&(1<<i))
        dst=_swizzle_glsl(active)
        a=_swizzle_glsl(tuple(self.a[i] for i in active))
        b=_swizzle_glsl(tuple(self.b[i] for i in active))
        c=_swizzle_glsl(tuple(self.c[i] for i in active))
        return f"r{self.dst}.{dst}=r{self.a_reg}.{a}*r{self.b_reg}.{b}+r{self.c_reg}.{c};"

def decode_mad_instruction(raw, *, end):
    """Canonical full-float unconditional MAD R0..3, three swizzled R0..3."""
    w,x,y,z=_instruction(raw)
    mask=(w>>9)&15
    if (w & ~((15<<9)|(3<<1)) != (0x04000000|int(end)) or not mask or
            x & ~((255<<9)|(3<<2)) != 0x1c9c0000 or
            y & ~((255<<9)|(3<<2)) != 0 or z & ~((255<<9)|(3<<2)) != 0):
        raise Unsupported("expected canonical full-float MAD R0..3, three R0..3 swizzled operands")
    return MadInstruction((w>>1)&3,(x>>2)&3,(y>>2)&3,(z>>2)&3,_swizzle(x),_swizzle(y),_swizzle(z),mask)

@dataclass(frozen=True)
class FloorInstruction:
    dst: int
    src_reg: int
    lanes: tuple
    write_mask: int

    def execute(self, bank):
        if len(bank)!=4 or any(len(r)!=4 for r in bank):
            raise Unsupported("incomplete FLR register bank")
        out=list(bank[self.dst])
        for i in range(4):
            if not self.write_mask&(1<<i):continue
            v=bank[self.src_reg][self.lanes[i]]
            if (v is None or not math.isfinite(v) or abs(v)>2 or v*256!=int(v*256)
                    or (v==0 and math.copysign(1,v)<0)):
                raise Unsupported("FLR requires defined signed exact Q8 lanes in [-2,2], no -0")
            out[i]=float(int(v*256)//256)
        return tuple(tuple(out) if i==self.dst else tuple(r) for i,r in enumerate(bank))

    def glsl_statement(self):
        active=tuple(i for i in range(4) if self.write_mask&(1<<i))
        dst=_swizzle_glsl(active)
        src=_swizzle_glsl(tuple(self.lanes[i] for i in active))
        return f"r{self.dst}.{dst}=floor(r{self.src_reg}.{src});"

def decode_floor_instruction(raw, *, end):
    """Canonical full-float unconditional FLR R0..3, one swizzled R0..3."""
    w,x,y,z=_instruction(raw)
    mask=(w>>9)&15
    if (w & ~((15<<9)|(3<<1)) != (0x11000000|int(end)) or not mask or
            x & ~((255<<9)|(3<<2)) != 0x1c9c0000 or y!=0x0001c800 or z!=0x0001c800):
        raise Unsupported("expected canonical full-float FLR R0..3, one R0..3 swizzled operand")
    return FloorInstruction((w>>1)&3,(x>>2)&3,_swizzle(x),mask)

@dataclass(frozen=True)
class RegisterInputMov:
    source: str
    dst: int
    lanes: tuple
    write_mask: int

def decode_register_input_mov(raw):
    """Reuse exact old initial MOV grammar after stripping bounded dst bits."""
    w,x,y,z=_instruction(raw)
    dst=(w>>1)&63
    if dst>3:raise Unsupported("input MOV temp outside bounded bank")
    # Delegate all unchanged encoding validation to old canonical R0 decoder.
    stripped=w&~(63<<1)
    first=pack(">HH",stripped&65535,stripped>>16)+raw[4:]
    program,mask=_input_mov(first,False)
    return RegisterInputMov(program.source,dst,program.lanes,mask)

def _input_mov(raw, end):
    if len(raw)!=16: raise Unsupported("supported fragment program: exactly one 16-byte instruction")
    # File words are big endian, with the two 16-bit halves exchanged; not a byte reversal.
    w,x,y,z=_instruction(raw)
    if (w>>24)&63 != 1 or y>>31: raise Unsupported("not the supported vector MOV")
    if bool(w & 1) != end: raise Unsupported("unexpected LAST on input MOV")
    src=(w>>13)&15
    if src not in (1,4): raise Unsupported("input outside COL0 or TEX0")
    # A standalone MOV must write all four output lanes. An initial MOV
    # may write only live lanes: the binary decoder must prove all reads defined.
    mask = (w >> 9) & 15
    if (w & ~((15<<13) | (15<<9)) != (0x01000000 | int(end)) or
            not mask or (end and mask != 15)):
        raise Unsupported("destination, mask or precision outside supported R0")
    if x & ~(255<<9) != 0x1c9c0001: raise Unsupported("noncanonical source/condition/modifier")
    if y!=0x0001c800 or z!=0x3fe1c800: raise Unsupported("unexpected inactive operand, flow or interpolation")
    return Program("col0" if src==1 else "tex0",_swizzle(x)), mask


def decode(raw):
    return _input_mov(raw, True)[0]


@dataclass(frozen=True)
class BinaryProgram(Program):
    lhs: tuple
    rhs: tuple
    defined_mask: int
    symbol = "?"

    def arithmetic(self,register):
        raise Unsupported("unknown binary arithmetic")

    def evaluate(self, varying):
        # Never supply a fabricated value for an unwritten lane: both operand
        # reads were proven defined before constructing this program.
        if len(varying)!=4: raise Unsupported("incomplete varying")
        register = tuple(varying[s] if self.defined_mask & (1<<i) else None
                         for i,s in enumerate(self.lanes))
        return self.arithmetic(register)

    def glsl(self):
        if self.defined_mask == 15:
            first = f"vec4 r0={self.source}.{_swizzle_glsl(self.lanes)};"
        else:
            active = tuple(i for i in range(4) if self.defined_mask & (1<<i))
            dst = _swizzle_glsl(active)
            src = _swizzle_glsl(tuple(self.lanes[i] for i in active))
            first = f"vec4 r0;r0.{dst}={self.source}.{src};"
        return ("#version 450\nlayout(location=0) in vec4 "+self.source+";\n"
                "layout(location=0) out vec4 target;\n"
                f"void main(){{{first}"
                f"target=r0.{_swizzle_glsl(self.lhs)}{self.symbol}r0.{_swizzle_glsl(self.rhs)};}}\n")


@dataclass(frozen=True)
class MultiplyProgram(BinaryProgram):
    symbol = "*"
    def arithmetic(self, register):
        return _multiply(register,self.lhs,self.rhs)


@dataclass(frozen=True)
class AddProgram(BinaryProgram):
    symbol = "+"
    def arithmetic(self,register):
        return _add(register,self.lhs,self.rhs)


@dataclass(frozen=True)
class Dot3Program(Program):
    defined_mask: int
    operation: Dot3Instruction

    def evaluate(self,varying):
        if len(varying)!=4:raise Unsupported("incomplete varying")
        register=tuple(varying[s] if self.defined_mask&(1<<i) else None
                       for i,s in enumerate(self.lanes))
        return self.operation.execute(register)

    def glsl(self):
        active=tuple(i for i in range(4) if self.defined_mask&(1<<i))
        dst=_swizzle_glsl(active)
        src=_swizzle_glsl(tuple(self.lanes[i] for i in active))
        if self.defined_mask==15:
            first=f"vec4 r0={self.source}.{src};"
        else:
            first=f"vec4 r0;r0.{dst}={self.source}.{src};"
        operation=self.operation
        lhs=_swizzle_glsl(operation.lhs[:3]);rhs=_swizzle_glsl(operation.rhs[:3])
        active=tuple(i for i in range(4) if operation.write_mask&(1<<i))
        dst=_swizzle_glsl(active)
        result="d" if len(active)==1 else f"vec{len(active)}(d)"
        return ("#version 450\nlayout(location=0) in vec4 "+self.source+";\n"
                "layout(location=0) out vec4 target;\n"
                f"void main(){{{first}float d=dot(r0.{lhs},r0.{rhs});r0.{dst}={result};target=r0;}}\n")


@dataclass(frozen=True)
class FractionProgram(Program):
    defined_mask: int
    operation: FrcInstruction

    def evaluate(self,varying):
        if len(varying)!=4:raise Unsupported("incomplete varying")
        register=tuple(varying[s] if self.defined_mask&(1<<i) else None
                       for i,s in enumerate(self.lanes))
        return self.operation.execute(register)

    def glsl(self):
        active=tuple(i for i in range(4) if self.defined_mask&(1<<i))
        dst=_swizzle_glsl(active)
        src=_swizzle_glsl(tuple(self.lanes[i] for i in active))
        first=f"vec4 r0={self.source}.{src};" if self.defined_mask==15 else f"vec4 r0;r0.{dst}={self.source}.{src};"
        return ("#version 450\nlayout(location=0) in vec4 "+self.source+";\n"
                "layout(location=0) out vec4 target;\n"
                f"void main(){{{first}{self.operation.glsl_statement()}target=r0;}}\n")


@dataclass(frozen=True)
class MultiMinProgram(Program):
    initializers: tuple
    operation: MinInstruction
    input_lanes: tuple

    def evaluate(self,varying):
        if len(varying)!=4:raise Unsupported("incomplete varying")
        bank=[[None]*4 for _ in range(4)]
        for m in self.initializers:
            for i in range(4):
                if m.write_mask&(1<<i):bank[m.dst][i]=varying[m.lanes[i]]
        return self.operation.execute(bank)[0]

    def glsl(self):
        first="vec4 r0,r1,r2,r3;"
        for m in self.initializers:
            active=tuple(i for i in range(4) if m.write_mask&(1<<i))
            dst=_swizzle_glsl(active);src=_swizzle_glsl(tuple(m.lanes[i] for i in active))
            first+=f"r{m.dst}.{dst}={self.source}.{src};"
        return ("#version 450\nlayout(location=0) in vec4 "+self.source+";\n"
                "layout(location=0) out vec4 target;\n"
                f"void main(){{{first}{self.operation.glsl_statement()}target=r0;}}\n")

@dataclass(frozen=True)
class MultiMaxProgram(MultiMinProgram):
    operation: MaxInstruction

    def evaluate(self,varying):
        if len(varying)!=4:raise Unsupported("incomplete varying")
        bank=[[None]*4 for _ in range(4)]
        for m in self.initializers:
            for i in range(4):
                if m.write_mask&(1<<i):bank[m.dst][i]=varying[m.lanes[i]]
        return self.operation.execute(bank)[self.operation.dst]

    def glsl(self):
        first="vec4 r0,r1,r2,r3;"
        for m in self.initializers:
            active=tuple(i for i in range(4) if m.write_mask&(1<<i))
            dst=_swizzle_glsl(active);src=_swizzle_glsl(tuple(m.lanes[i] for i in active))
            first+=f"r{m.dst}.{dst}={self.source}.{src};"
        return ("#version 450\nlayout(location=0) in vec4 "+self.source+";\n"
                "layout(location=0) out vec4 target;\n"
                f"void main(){{{first}{self.operation.glsl_statement()}target=r{self.operation.dst};}}\n")

@dataclass(frozen=True)
class MultiFloorProgram(MultiMaxProgram):
    operation: FloorInstruction

@dataclass(frozen=True)
class TwoFrcProgram(MultiMinProgram):
    operation: tuple

    def initial_bank(self,varying):
        if len(varying)!=4:raise Unsupported("incomplete varying")
        bank=tuple(tuple(None for _ in range(4)) for _ in range(4))
        for m in self.initializers:
            value=tuple(varying[m.lanes[i]] if m.write_mask&(1<<i) else None for i in range(4))
            bank=tuple(value if j==m.dst else r for j,r in enumerate(bank))
        return bank

    def evaluate_intermediates(self,varying):
        bank=self.initial_bank(varying)
        first=self.operation[0].execute(bank)
        second=self.operation[1].execute(first)
        return first,second

    def evaluate(self,varying):
        return self.evaluate_intermediates(varying)[1][self.operation[1].dst]

    def glsl(self):
        first="vec4 r0,r1,r2,r3;"
        for m in self.initializers:
            active=tuple(i for i in range(4) if m.write_mask&(1<<i))
            dst=_swizzle_glsl(active);src=_swizzle_glsl(tuple(m.lanes[i] for i in active))
            first+=f"r{m.dst}.{dst}={self.source}.{src};"
        stmt="".join(op.glsl_statement() for op in self.operation)
        return ("#version 450\nlayout(location=0) in vec4 "+self.source+";\n"
                "layout(location=0) out vec4 target;\n"
                f"void main(){{{first}{stmt}target=r{self.operation[1].dst};}}\n")

def _decode_two_frc(local,offset,moves,masks,index):
    # Exactly two genuine nonterminal FRC rows, then canonical terminal
    # identity MOV from the second destination. No arbitrary sequence.
    if not moves:raise Unsupported("two-FRC window requires input MOV")
    pos=offset+index*16
    ops=tuple(decode_register_frc_instruction(local[pos+j*16:pos+(j+1)*16],end=False) for j in range(2))
    live=masks.copy()
    for op in ops:
        if any(not live[op.src_reg]&(1<<op.lanes[j]) for j in range(4) if op.write_mask&(1<<j)):
            raise Unsupported("two-FRC window reads undefined temporary lane")
        live[op.dst]|=op.write_mask
    if live[ops[1].dst]!=15:raise Unsupported("two-FRC window leaves undefined output lane")
    if _instruction(local[pos+32:pos+48])!=(0x01001e01,0x1c9dc800|(ops[1].dst<<2),0x0001c800,0x0001c800):
        raise Unsupported("two-FRC window requires canonical terminal identity MOV to R0")
    selected=tuple(m.lanes[j] for m in moves for j in range(4) if m.write_mask&(1<<j))
    return TwoFrcProgram(moves[0].source,(),tuple(moves),ops,selected)

@dataclass(frozen=True)
class MultiMadProgram(MultiMaxProgram):
    operation: MadInstruction

def execute_mad_frc_window(bank,mad,frc):
    """Two genuine arithmetic rows, with dynamic dependent-domain proof."""
    first=mad.execute(bank)
    if frc.src_reg==mad.dst:
        for i in range(4):
            lane=frc.lanes[i]
            if frc.write_mask&(1<<i) and mad.write_mask&(1<<lane):
                v=first[mad.dst][lane]
                # MAD can produce exact Q16 and magnitude up to six. Only
                # a consumed Q8 value inside the existing FRC domain is
                # admitted; an unconsumed wide result remains intact.
                if abs(v)>2 or v*256!=int(v*256):
                    raise Unsupported("consumed MAD result outside bounded FRC Q8 domain")
    return first,frc.execute(first)

@dataclass(frozen=True)
class MixedMadFrcProgram(TwoFrcProgram):
    def evaluate_intermediates(self,varying):
        return execute_mad_frc_window(self.initial_bank(varying),*self.operation)

def _decode_mad_frc_window(local,pos,moves,masks,mad):
    if not moves:raise Unsupported("MAD/FRC window requires input MOV")
    live=masks.copy()
    for j in range(4):
        if mad.write_mask&(1<<j) and any(not live[r]&(1<<lanes[j]) for r,lanes in
                                        ((mad.a_reg,mad.a),(mad.b_reg,mad.b),(mad.c_reg,mad.c))):
            raise Unsupported("MAD/FRC window MAD reads undefined lane")
    live[mad.dst]|=mad.write_mask
    frc=decode_register_frc_instruction(local[pos+16:pos+32],end=False)
    if any(not live[frc.src_reg]&(1<<frc.lanes[j]) for j in range(4) if frc.write_mask&(1<<j)):
        raise Unsupported("MAD/FRC window FRC reads undefined lane")
    live[frc.dst]|=frc.write_mask
    if live[frc.dst]!=15:raise Unsupported("MAD/FRC window leaves undefined output lane")
    if _instruction(local[pos+32:pos+48])!=(0x01001e01,0x1c9dc800|(frc.dst<<2),0x0001c800,0x0001c800):
        raise Unsupported("MAD/FRC window requires canonical terminal identity MOV to R0")
    selected=tuple(m.lanes[j] for m in moves for j in range(4) if m.write_mask&(1<<j))
    return MixedMadFrcProgram(moves[0].source,(),tuple(moves),(mad,frc),selected)

def _decode_multi_mad(local,offset,moves,masks,index):
    # One actual nonterminal MAD with strict identity export from its dst.
    pos=offset+index*16
    op=decode_mad_instruction(local[pos:pos+16],end=False)
    next_word,_,_,_=_instruction(local[pos+16:pos+32])
    if (next_word>>24)&63==0x10 and not next_word&1:
        return _decode_mad_frc_window(local,pos,moves,masks,op)
    if not moves:raise Unsupported("MAD requires input MOV")
    for j in range(4):
        if op.write_mask&(1<<j) and any(not masks[r]&(1<<lanes[j]) for r,lanes in
                                       ((op.a_reg,op.a),(op.b_reg,op.b),(op.c_reg,op.c))):
            raise Unsupported("MAD reads undefined temporary lane")
    if masks[op.dst]|op.write_mask!=15:raise Unsupported("MAD leaves undefined output lane")
    if _instruction(local[pos+16:pos+32])!=(0x01001e01,0x1c9dc800|(op.dst<<2),0x0001c800,0x0001c800):
        raise Unsupported("MAD requires canonical terminal identity MOV to R0")
    selected=tuple(m.lanes[j] for m in moves for j in range(4) if m.write_mask&(1<<j))
    return MultiMadProgram(moves[0].source,(),tuple(moves),op,selected)

def _decode_multi_floor(local,offset,moves,masks,index):
    # A real nonterminal FLR and strict identity export from its destination.
    pos=offset+index*16
    op=decode_floor_instruction(local[pos:pos+16],end=False)
    if not moves:raise Unsupported("FLR requires input MOV")
    for j in range(4):
        if op.write_mask&(1<<j) and not masks[op.src_reg]&(1<<op.lanes[j]):
            raise Unsupported("FLR reads undefined temporary lane")
    if masks[op.dst]|op.write_mask!=15:raise Unsupported("FLR leaves undefined output lane")
    if _instruction(local[pos+16:pos+32])!=(0x01001e01,0x1c9dc800|(op.dst<<2),0x0001c800,0x0001c800):
        raise Unsupported("FLR requires canonical terminal identity MOV to R0")
    selected=tuple(m.lanes[j] for m in moves for j in range(4) if m.write_mask&(1<<j))
    return MultiFloorProgram(moves[0].source,(),tuple(moves),op,selected)

def _decode_multi_max(local,offset,moves,masks,index):
    # Genuine nonterminal MAX followed by one canonical full identity MOV
    # from its destination into terminal R0. No other instruction admitted.
    pos=offset+index*16
    op=decode_max_instruction(local[pos:pos+16],end=False)
    if not moves:raise Unsupported("MAX requires input MOV")
    for j in range(4):
        if op.write_mask&(1<<j) and (not masks[op.lhs_reg]&(1<<op.lhs[j]) or not masks[op.rhs_reg]&(1<<op.rhs[j])):
            raise Unsupported("MAX reads undefined temporary lane")
    if masks[op.dst]|op.write_mask!=15:raise Unsupported("MAX leaves undefined output lane")
    if _instruction(local[pos+16:pos+32])!=(0x01001e01,0x1c9dc800|(op.dst<<2),0x0001c800,0x0001c800):
        raise Unsupported("MAX requires canonical terminal identity MOV to R0")
    selected=tuple(m.lanes[j] for m in moves for j in range(4) if m.write_mask&(1<<j))
    return MultiMaxProgram(moves[0].source,(),tuple(moves),op,selected)

def _decode_multi_min(local,offset):
    # At most three input MOVs with distinct destination registers and one
    # terminal MIN to R0. All MOVs read the same proven COL0 or TEX0 varying.
    # This is isolated instruction coverage, not arbitrary shader control.
    moves=[];masks=[0]*4
    for i in range(4):
        raw=local[offset+i*16:offset+(i+1)*16]
        w,_,_,_=_instruction(raw)
        if (w>>24)&63==4:return _decode_multi_mad(local,offset,moves,masks,i)
        if (w>>24)&63==0x10:return _decode_two_frc(local,offset,moves,masks,i)
        if (w>>24)&63==0x11:return _decode_multi_floor(local,offset,moves,masks,i)
        if (w>>24)&63==9:return _decode_multi_max(local,offset,moves,masks,i)
        if (w>>24)&63==8:
            if len(moves)<2:raise Unsupported("multi-register MIN requires at least two input MOVs")
            op=decode_min_instruction(raw,end=True)
            if op.dst!=0:raise Unsupported("terminal fragment output must be R0")
            for j in range(4):
                if op.write_mask&(1<<j) and (not masks[op.lhs_reg]&(1<<op.lhs[j]) or not masks[op.rhs_reg]&(1<<op.rhs[j])):
                    raise Unsupported("MIN reads undefined temporary lane")
            if masks[0]|op.write_mask!=15:raise Unsupported("MIN leaves undefined R0 output lane")
            selected=tuple(m.lanes[j] for m in moves for j in range(4) if m.write_mask&(1<<j))
            return MultiMinProgram(moves[0].source,(),tuple(moves),op,selected)
        if len(moves)==3:raise Unsupported("MIN prelude exceeds three MOVs")
        m=decode_register_input_mov(raw)
        if masks[m.dst] or (moves and moves[0].source!=m.source):raise Unsupported("duplicate temp MOV or mixed varying semantics")
        masks[m.dst]=m.write_mask;moves.append(m)
    raise Unsupported("missing terminal MIN")


def _exact_half(value):
    """Finite exact binary16 normal or +0 only: no half rounding is inferred."""
    try:
        if not math.isfinite(value) or (value==0 and math.copysign(1,value)<0):
            raise Unsupported("half MOV outside exact finite normal/+0 domain")
        if value!=0 and abs(value)<2**-14:
            raise Unsupported("half MOV subnormal outside proven domain")
        rounded=unpack(">e",pack(">e",value))[0]
    except (OverflowError,TypeError) as error:
        raise Unsupported("half MOV outside exact finite normal/+0 domain") from error
    if rounded!=value:
        raise Unsupported("half MOV requires already exactly representable binary16")
    return value


@dataclass(frozen=True)
class HalfConstantProgram(Program):
    defined_mask: int
    constant_mask: int
    constant_lanes: tuple
    literal: tuple

    def evaluate(self,varying):
        if len(varying)!=4:raise Unsupported("incomplete varying")
        register=tuple(_exact_half(varying[s]) if self.defined_mask&(1<<i) else None
                       for i,s in enumerate(self.lanes))
        return tuple(self.literal[self.constant_lanes[i]] if self.constant_mask&(1<<i) else v
                     for i,v in enumerate(register))

    def glsl(self):
        written=tuple(i for i in range(4) if self.defined_mask&(1<<i))
        dst=_swizzle_glsl(written)
        src=_swizzle_glsl(tuple(self.lanes[i] for i in written))
        constant=tuple(i for i in range(4) if self.constant_mask&(1<<i))
        cdst=_swizzle_glsl(constant)
        values=tuple(repr(float(self.literal[self.constant_lanes[i]])) for i in constant)
        result=values[0] if len(values)==1 else f"vec{len(values)}("+",".join(values)+")"
        # Full host floats are exact for the validated binary16 values.
        # This is not a general emulation of H precision or rounding.
        return ("#version 450\nlayout(location=0) in vec4 "+self.source+";\n"
                "layout(location=0) out vec4 target;\n"
                f"void main(){{vec4 r0;r0.{dst}={self.source}.{src};r0.{cdst}={result};target=r0;}}\n")


def decode_half_constant(raw):
    """Two canonical unconditional H MOVs into full R0, with embedded constant."""
    if len(raw)!=48:
        raise Unsupported("half literal program requires two instructions and one complete constant slot")
    w,x,y,z=_instruction(raw[:16])
    mask=(w>>9)&15
    if (w & ~(15<<9)!=0x01408000 or not 1<=mask<15 or
            x & ~(255<<9)!=0x1c9c0001 or y!=0x0001c800 or z!=0x3fe1c800):
        raise Unsupported("expected partial H MOV full R0 from TEX0")
    lanes=_swizzle(x)
    w,x,y,z=_instruction(raw[16:32])
    constant_mask=(w>>9)&15
    if (w & ~(15<<9)!=0x01400001 or not constant_mask or mask|constant_mask!=15 or
            x & ~(255<<9)!=0x1c9c0002 or y!=0x0001c800 or z!=0x0001c800):
        raise Unsupported("expected terminal H MOV full R0 from inline constant with defined output")
    constant_lanes=_swizzle(x)
    # Constant words are halfword-swapped float32, not four half floats.
    literal=tuple(unpack(">f",pack(">I",bits))[0] for bits in _instruction(raw[32:48]))
    for i in range(4):
        if constant_mask&(1<<i):
            _exact_half(literal[constant_lanes[i]])
    return HalfConstantProgram("tex0",lanes,mask,constant_mask,constant_lanes,literal)


def _decode_bound_input(local, offset):
    first = local[offset:offset+16]
    w, _, _, _ = _instruction(first)
    if w & 1:
        return decode(first)
    if (w>>24)&63==1 and (w>>22)&3==1:
        return decode_half_constant(local[offset:offset+48])
    # Multi-register path is separately admitted only for MOV prelude,
    # never as a replacement for existing MOV/MUL/ADD/DP3/FRC paths.
    if len(local)>=offset+32:
        second_word,_,_,_=_instruction(local[offset+16:offset+32])
        if (w>>24)&63==1 and ((second_word>>24)&63 in (1,4,9,0x11) or ((second_word>>24)&63==0x10 and not second_word&1)):
            return _decode_multi_min(local,offset)
    initial, mask = _input_mov(first, False)
    second=local[offset+16:offset+32]
    word,_,_,_=_instruction(second)
    if (word>>24)&63==0x10:
        op=decode_frc_instruction(second,end=True)
        if any(not (mask&(1<<op.lanes[i])) for i in range(4) if op.write_mask&(1<<i)):
            raise Unsupported("FRC reads a lane not written by input MOV")
        if mask|op.write_mask!=15:
            raise Unsupported("FRC leaves an undefined output lane")
        return FractionProgram(initial.source,initial.lanes,mask,op)
    if (word>>24)&63==5:
        op=decode_dp3_instruction(second,end=True)
        if any(not (mask&(1<<lane)) for lane in op.lhs[:3]+op.rhs[:3]):
            raise Unsupported("DP3 reads a lane not written by input MOV")
        if (mask|op.write_mask)!=15:
            raise Unsupported("DP3 leaves an undefined output lane")
        return Dot3Program(initial.source,initial.lanes,mask,op)
    opcode, lhs, rhs = _terminal_binary(second)
    if any(not (mask & (1<<lane)) for lane in lhs+rhs):
        raise Unsupported("binary instruction reads a lane not written by input MOV")
    cls=MultiplyProgram if opcode==2 else AddProgram
    return cls(initial.source, initial.lanes, lhs, rhs, mask)


@dataclass(frozen=True)
class TextureProgram:
    # Keep an immutable view of guest bytes. Rows may include padding.
    memory: bytes
    offset: int
    width: int
    height: int
    pitch: int
    coords: tuple
    lanes: tuple
    has_mov: bool
    mul_rhs: tuple | None = None
    add_rhs: tuple | None = None
    rgb565: bool = False
    dummy_rgb555: bool = False
    dummy_rgb888: bool = False
    source = "tex0"

    def evaluate(self, varying):
        if len(varying) != 4:
            raise Unsupported("incomplete TEX0")
        u, v = (varying[i] for i in self.coords)
        if not math.isfinite(u) or not math.isfinite(v):
            raise Unsupported("non-finite coordinate")
        x = min(self.width - 1, int(max(0, min(1, u)) * self.width))
        y = min(self.height - 1, int(max(0, min(1, v)) * self.height))
        pos = self.offset + y * self.pitch + x * (2 if self.rgb565 or self.dummy_rgb555 else 4)
        if self.rgb565 or self.dummy_rgb555:
            word=int.from_bytes(self.memory[pos:pos+2],"big")
            if self.dummy_rgb555:
                r,g,b=(word//1024)%32,(word//32)%32,word%32
                r,g,b,a=r*8+r//4,g*8+g//4,b*8+b//4,255
            else:
                r,g,b=word//2048,(word//32)%64,word%32
                r,g,b,a=r*8+r//4,g*4+g//16,b*8+b//4,255
        else:
            a,r,g,b=self.memory[pos:pos+4]
            if self.dummy_rgb888: a=255
        rgba = tuple(channel / 255 for channel in (r, g, b, a))
        if self.mul_rhs is not None:
            return _multiply(rgba, self.lanes, self.mul_rhs)
        if self.add_rhs is not None:
            return _add(rgba,self.lanes,self.add_rhs)
        return tuple(rgba[i] for i in self.lanes)

    def glsl(self):
        sw = "".join("xyzw"[i] for i in self.lanes)
        uv = "".join("xy"[i] for i in self.coords)
        if self.mul_rhs is not None:
            result = "r0." + sw + "*r0." + _swizzle_glsl(self.mul_rhs)
        elif self.add_rhs is not None:
            result = "r0." + sw + "+r0." + _swizzle_glsl(self.add_rhs)
        else:
            result = "r0." + sw if self.has_mov else "r0"
        return ("#version 450\nlayout(binding=0) uniform sampler2D unit0;\n"
                "layout(location=0) in vec4 tex0;\nlayout(location=0) out vec4 target;\n"
                f"void main(){{vec4 r0=textureLod(unit0,tex0.{uv},0.0);target={result};}}\n")

def _instruction(data):
    if len(data) != 16:
        raise Unsupported("incomplete fragment instruction")
    return tuple((u >> 16) | ((u & 65535) << 16) for u in unpack(">4I", data))

def _texture(state, local, pc):
    # Canonical 15-word stream from texture-reference, checked independently
    # of the C++ FIFO decoder used by the Vulkan worker.
    words = unpack(">15I", state)
    offset, fmt, size, stride = words[1],words[2],words[6],words[8]
    if fmt not in (0x0001a529,0x0001a429,0x0001bd29,0x0001be29) or words != (0x00081a00, offset, fmt, 0x00041a10, 0xaae4,
                 0x00041a18, size, 0x00041840, stride, 0x00041a0c, 0x80000000,
                 0x00041a14, 0x01012000, 0x00041a08, 0x00030303):
        raise Unsupported("expected linear local ARGB8, RGB565, D1RGB555 or D8RGB888, nearest clamp, unit 0")
    width, height, pitch = size >> 16, size & 65535, stride & 65535
    rgb565=fmt==0x0001a429
    dummy_rgb555=fmt==0x0001bd29
    dummy_rgb888=fmt==0x0001be29
    bpp=2 if rgb565 or dummy_rgb555 else 4
    if (offset % 4 or stride >> 16 != 0x10 or pitch % 4 or pitch < width*bpp or
            not 1 <= width <= 256 or not 1 <= height <= 256 or
            offset + (height-1)*pitch + width*bpp > len(local)):
        raise Unsupported("invalid texture address, dimensions or pitch")
    w, x, y, z = _instruction(local[pc:pc+16])
    # TEX R0.xyzw, TEX0.{xyxy|yxyx}, unit 0. Only .xy of the
    # swizzled input is consumed by this two-dimensional profile.
    if (w & ~1 != 0x17009e00 or x not in (0x1c9c8801, 0x1c9c2201) or
            y != 0x0001c800 or z != 0x3fe1c800):
        raise Unsupported("unsupported TEX encoding")
    coords = ((x >> 9) & 3, (x >> 11) & 3)
    has_mov, mul_rhs, add_rhs = False, None, None
    lanes = (0, 1, 2, 3)
    if not w & 1:
        # R0 is the only defined temporary. Require full write, LAST, no input.
        second = local[pc+16:pc+32]
        w, x, y, z = _instruction(second)
        if w in (0x02001e01,0x03001e01):
            if rgb565 or dummy_rgb555 or dummy_rgb888: raise Unsupported("packed/dummy RGB arithmetic precision outside byte-routing profile")
            opcode, lanes, rhs = _terminal_binary(second)
            if opcode==2: mul_rhs=rhs
            else: add_rhs=rhs
        elif (w == 0x01001e01 and x & ~(255 << 9) == 0x1c9c0000 and
                y == 0x0001c800 and z == 0x0001c800):
            lanes, has_mov = _swizzle(x), True
        else:
            raise Unsupported("expected terminal MOV, MUL or ADD from R0")
    return TextureProgram(bytes(local), offset, width, height, pitch, coords, lanes, has_mov, mul_rhs, add_rhs, rgb565, dummy_rgb555, dummy_rgb888)

def bind(fifo, local):
    """Subset of PSL1GHT LoadFragmentProgramLocation, DMA local offset only."""
    if len(fifo) not in (16,24,84) or not 16<=len(local)<=4096:
        raise Unsupported("FP bind size or capture memory outside fixture limits")
    state, fifo = (fifo[:60], fifo[60:]) if len(fifo)==84 else (None, fifo)
    words=unpack(">"+str(len(fifo)//4)+"I",fifo)
    if words[0]!=0x000408e4: raise Unsupported("expected single increasing FP_ADDRESS packet")
    address=words[1]
    if address&0xff!=1 or address>0x1fffffff: raise Unsupported("only aligned local FP address")
    offset=address&~255
    if offset+16>len(local): raise Unsupported("FP address outside captured local memory")
    if words[-2:]!=(0x00041d60,0x02000440): raise Unsupported("expected full R0 FP_CONTROL, 2-register profile")
    if state is not None:
        if words[2:-2] != (0x00040b40, 1):
            raise Unsupported("TEX requires 2D coordinate control")
        return _texture(state, local, offset)
    p=_decode_bound_input(local, offset)
    # In this pinned compiler's canonical loader output flag bit 0 means no .zw used.
    mask = p.defined_mask if isinstance(p,(BinaryProgram,Dot3Program,FractionProgram,HalfConstantProgram)) else 15
    selected = p.input_lanes if isinstance(p,MultiMinProgram) else tuple(p.lanes[i] for i in range(4) if mask & (1<<i))
    want=(0x00040b40,int(max(selected)<2)) if p.source=="tex0" else ()
    if words[2:-2]!=want: raise Unsupported("TEX0 coord control absent, contradictory or unsupported")
    return p
