#pragma once
#include "spu_positive_dfa.hpp"

namespace cellseed::spu_fp {
// Two-limb exact unsigned product. Inputs are at most 53 bits, so
// intermediate 32x21 terms and their carries fit safely in uint64_t.
struct Product106 { U64 hi, lo; };
constexpr Product106 product53(U64 a,U64 b) noexcept {
    constexpr U64 mask32=0xffff'ffffu;
    const U64 a0=a&mask32,a1=a>>32,b0=b&mask32,b1=b>>32;
    const U64 p=a0*b0;
    const U64 middle=a1*b0+(p>>32);
    const U64 last=a0*b1+(middle&mask32);
    return {a1*b1+(middle>>32)+(last>>32),(last<<32)|(p&mask32)};
}

// Bounded nearest-even DFM. Normal/signed-zero plus exact invalid infinity*zero.
// Exact portable integer significand multiplication, no host FP.
// Refuse tiny-before-rounding rather than approximate gradual underflow.
constexpr std::optional<Sum> multiply(U64 lhs,U64 rhs) noexcept {
    constexpr U64 sign=U64{1}<<63;
    const U64 out_sign=(lhs^rhs)&sign,a=lhs&~sign,b=rhs&~sign;
    // IBM SPU ISA 1.2 §§9.2,9.2.2: multiplication of infinity by zero
    // raises INV. No NaN operand is present, so the result is the default
    // positive quiet NaN, with neither NaN-propagation nor INX flag.
    if((a==infinity&&!b)||(!a&&b==infinity))
        return Sum{U64{0x7ff8'0000'0000'0000},0x0400u};
    if(!accept(a)||!accept(b))return std::nullopt;
    if(!a||!b)return Sum{out_sign,0};
    const auto product=product53((a&frac)|one,(b&frac)|one);
    const bool carry=(product.hi&(U64{1}<<41))!=0; // normalized product bit 105
    const unsigned shift=carry?53u:52u;
    int e=static_cast<int>(a>>52)+static_cast<int>(b>>52)-1023+(carry?1:0);
    if(e<1)return std::nullopt;
    U64 sig=(product.hi<<(64-shift))|(product.lo>>shift);
    const U64 remainder=product.lo&((U64{1}<<shift)-1),half=U64{1}<<(shift-1);
    if(remainder>half||(remainder==half&&(sig&1u)))++sig;
    if(sig==one*2){sig=one;++e;}
    if(e>=2047)return Sum{out_sign|infinity,overflow|inexact};
    return Sum{out_sign|(static_cast<U64>(e)<<52)|(sig&frac),remainder?inexact:0u};
}
} // namespace cellseed::spu_fp
