"""Bounded full-float MOV, MUL, ADD and texture-unit-zero TEX programs."""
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


def _decode_bound_input(local, offset):
    first = local[offset:offset+16]
    w, _, _, _ = _instruction(first)
    if w & 1:
        return decode(first)
    initial, mask = _input_mov(first, False)
    opcode, lhs, rhs = _terminal_binary(local[offset+16:offset+32])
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
    mask = p.defined_mask if isinstance(p,BinaryProgram) else 15
    selected = tuple(p.lanes[i] for i in range(4) if mask & (1<<i))
    want=(0x00040b40,int(max(selected)<2)) if p.source=="tex0" else ()
    if words[2:-2]!=want: raise Unsupported("TEX0 coord control absent, contradictory or unsupported")
    return p
