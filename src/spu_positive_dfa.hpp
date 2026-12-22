#pragma once
#include <cstdint>
#include <optional>
#include <utility>
namespace cellseed::spu_fp {
using U64=std::uint64_t;
struct Sum { U64 bits; std::uint32_t flags; };
constexpr U64 one=U64{1}<<52, frac=one-1, infinity=U64{0x7ff}<<52;
constexpr std::uint32_t inexact=0x0800,overflow=0x2000;
// Logical right shift retaining a sticky least-significant bit iff any lost bit was set.
constexpr U64 jam(U64 v,unsigned n) noexcept {
    if (!n) return v;
    if (n>=64) return v!=0;
    return (v>>n) | ((v & ((U64{1}<<n)-1)) != 0);
}
constexpr bool accept(U64 bits) noexcept {
    return bits==0 || (bits>=one && bits<infinity);
}
// Nearest-even at the supplied exponent, after normalization.
constexpr Sum rounded(U64 total,unsigned e) noexcept {
    const unsigned tail=static_cast<unsigned>(total&7u);
    auto sig=total>>3;
    if (tail>4 || (tail==4 && (sig&1u))) ++sig;
    if (sig==one*2) {sig=one;++e;}
    if (e>=2047) return Sum{infinity,overflow|inexact};
    return Sum{(U64{e}<<52)|(sig&frac),tail ? inexact : 0u};
}
// Restricted binary64 add. No NaN, signed input, subnormal, non-nearest
// mode or host floating point. The caller commits both slices or neither.
constexpr std::optional<Sum> positive_add(U64 a,U64 b) noexcept {
    if (!accept(a)||!accept(b)) return std::nullopt;
    if (a<b) std::swap(a,b);
    if (!b) return Sum{a,0};
    unsigned e=static_cast<unsigned>(a>>52);
    const auto distance=e-static_cast<unsigned>(b>>52);
    // 53-bit significands plus three guard/round/sticky bits; adding them
    // fits in 57 bits even before re-normalizing a carry.
    auto total=(((a&frac)|one)<<3)+jam(((b&frac)|one)<<3,distance);
    if (total >= (one<<4)) {total=jam(total,1);++e;}
    return rounded(total,e);
}

// DFS supports both signs, including signed zeros. Its input contract is
// deliberately independent of the original restricted DFA profile.
constexpr std::optional<Sum> subtract(U64 lhs,U64 rhs) noexcept {
    constexpr U64 sign=U64{1}<<63;
    U64 a=lhs&~sign, b=rhs&~sign;
    if ((lhs^rhs)&sign) {
        auto result=positive_add(a,b);
        if (result) result->bits|=lhs&sign;
        return result;
    }
    if (!accept(a)||!accept(b)) return std::nullopt;
    if (a==b) return Sum{0,0};  // exact cancellation, nearest-even
    const U64 out_sign=(lhs&sign)^(a<b ? sign : 0);
    if (a<b) std::swap(a,b);
    if (!b) return Sum{out_sign|a,0};

    unsigned e=static_cast<unsigned>(a>>52);
    const auto distance=e-static_cast<unsigned>(b>>52);
    auto diff=(((a&frac)|one)<<3)-jam(((b&frac)|one)<<3,distance);
    // Substantial cancellation is possible only for distance <= 1, where
    // alignment is exact. Otherwise, at most one left shift is needed,
    // and the jammed bit stays strictly below the halfway bit.
    while (diff<(one<<3) && e>1) {diff<<=1;--e;}
    // Every input is an integer multiple of 2^-1074. A subnormal
    // difference is therefore always exact and sets neither INX nor UNF.
    if (diff<(one<<3)) return Sum{out_sign|(diff>>3),0};
    auto result=rounded(diff,e);
    result.bits|=out_sign;
    return result;
}
} // namespace cellseed::spu_fp
