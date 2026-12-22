"""Portable numeric regression policy for the bounded RGBA8 TEX+MUL fixture.

This is not a general tolerance mode for RSX replay: independent texel and
operand goldens plus separately measured binary32 TEX, binary32 MUL and
explicit-nearest UINT8 readbacks are prerequisites. Caller must obtain these
measurements from the validated probe, not synthesize them from the expected
result. The legacy raw RGBA comparison stays unconditionally byte-exact.
"""
from dataclasses import dataclass
import math
from struct import pack, unpack

SAMPLE_RELATIVE_BUDGET = 1e-5


class PrecisionMismatch(ValueError):
    pass


def require_strict_rgba8(expected, observed):
    """Strict legacy mode. There is deliberately no tolerance argument."""
    if len(expected)!=64 or len(observed)!=64:
        raise PrecisionMismatch("strict RGBA8 readback length")
    if expected!=observed:
        pixel=next(i//4 for i,(a,b) in enumerate(zip(expected,observed)) if a!=b)
        raise PrecisionMismatch(f"strict RGBA8 readback differs at pixel {pixel}")


def _f32(x):
    return unpack(">f",pack(">f",x))[0]


def _bits(x):
    return unpack(">I",pack(">f",x))[0]


def _from_bits(bits):
    return unpack(">f",pack(">I",bits))[0]


def _binary32_bounds(x):
    """Two adjacent positive binary32 values enclosing an exact result.

    Products of two binary32 significands fit exactly in binary64, and the
    small rational texel decode has ample binary64 precision to locate the
    enclosing pair. Exact binary32 values (including zero) require equality.
    """
    if not math.isfinite(x) or not 0<=x<=1:
        raise PrecisionMismatch("value outside normalized finite probe domain")
    f=_f32(x)
    if f==x: return f,f
    bits=_bits(f)
    return (f,_from_bits(bits+1)) if f<x else (_from_bits(bits-1),f)


def _byte_pixel(pixel):
    if len(pixel)!=4 or any(type(c) is not int or not 0<=c<=255 for c in pixel):
        raise PrecisionMismatch("expected complete RGBA8 values")
    return tuple(pixel)


def _pixel_f32(pixel):
    if len(pixel)!=4:
        raise PrecisionMismatch("incomplete float32 probe")
    result=tuple(float(x) for x in pixel)
    if any(not math.isfinite(x) or not 0<=x<=1 or _f32(x)!=x for x in result):
        raise PrecisionMismatch("expected measured binary32 normalized values")
    return result


def _lanes(values):
    if len(values)!=4 or any(type(i) is not int or not 0<=i<=3 for i in values):
        raise PrecisionMismatch("expected four independent operand selectors")
    return tuple(values)


@dataclass(frozen=True)
class PixelEvidence:
    strict_nearest: bool
    expected_nearest: tuple
    sample_adjacent: bool
    max_sample_relative_error: float


def verify_texture_mul_pixel(*, expected_texel, lhs, rhs, measured_sample,
                             measured_mul, measured_unorm, measured_explicit_uint):
    """Validate complete independent evidence before classifying a UNORM neighbor.

    `expected_texel` and operand lanes must come from the independent fixture
    reference; everything prefixed `measured_` must have been read back from
    the three corresponding probe attachments of the same captured workload.
    This validates data, not provenance. Missing probes cannot be accepted by
    substituting software output or by inspecting only the RGBA8 difference.
    """
    source=_byte_pixel(expected_texel)
    lhs,rhs=_lanes(lhs),_lanes(rhs)
    sampled=_pixel_f32(measured_sample)
    result=_pixel_f32(measured_mul)
    observed=_byte_pixel(measured_unorm)
    quantized=_byte_pixel(measured_explicit_uint)
    # Independent nearest golden directly from the integer texel channels.
    # The denominator 255 is odd, so these nonnegative products have no ties.
    # Do not recompute the expected nearest from measured GPU data.
    nearest=tuple((2*source[a]*source[b]+255)//510 for a,b in zip(lhs,rhs))
    sample_adjacent=True
    maximum=0.0
    for i,(c,x) in enumerate(zip(source,sampled)):
        exact=c/255.0
        lo,hi=_binary32_bounds(exact)
        sample_adjacent &= lo<=x<=hi
        # Endpoints are exact; all original texture fixture values are
        # nonzero. The 1e-5 budget is the documented fixed-function envelope,
        # not an allowance on regular shader ALU arithmetic.
        rel=abs(x-exact)/exact if exact else (0 if x==0 else math.inf)
        maximum=max(maximum,rel)
        if (c in (0,255) and x!=exact) or rel>SAMPLE_RELATIVE_BUDGET:
            raise PrecisionMismatch(f"texture sample outside independent channel {i} bound")
    for i,(x,a,b) in enumerate(zip(result,lhs,rhs)):
        lo,hi=_binary32_bounds(sampled[a]*sampled[b])
        if not lo<=x<=hi:
            raise PrecisionMismatch(f"float32 MUL channel {i} outside correctly-rounded measured operands")
    if quantized!=nearest:
        raise PrecisionMismatch("explicit nearest UINT8 readback differs from independent rational golden")
    for i,(x,c) in enumerate(zip(result,observed)):
        # Product f32 * 255 is exactly representable in binary64. Only the
        # two enclosing integers are allowed, NOT either +/-1 of the ideal
        # nearest. For exactly integral scaled output there is only one byte.
        scaled=x*255.0
        if c not in (math.floor(scaled),math.ceil(scaled)):
            raise PrecisionMismatch(f"UNORM8 channel {i} not an enclosing integer of measured output")
    return PixelEvidence(observed==nearest,nearest,sample_adjacent,maximum)
