#pragma once
#include "spu_positive_dfa.hpp"

namespace cellseed::spu_fp {
struct SingleRound { std::uint32_t bits,flags; };
// FRDS nearest-even bounded conversion from binary64 to binary32.
// Signed zeros, infinities and the exact positive canonical QNaN narrow
// without loss; finite normal inputs with
// normal or overflow outputs supported. No host FP or tiny approximation.
constexpr std::optional<SingleRound> round_to_single(U64 bits) noexcept {
    // IBM SPU ISA 1.2 §§9.2,9.2.1: the one positive canonical quiet
    // NaN propagates exactly to the canonical single quiet encoding.
    // No sign/payload bit of this input is lost, hence no NAN, INV or INX.
    // Other NaN signs/payloads, including signaling, remain unsupported.
    if(bits==U64{0x7ff8'0000'0000'0000})return SingleRound{0x7fc00000u,0};
    constexpr U64 sign64=U64{1}<<63;
    constexpr std::uint32_t single_inf=0x7f800000u;
    const auto sign=static_cast<std::uint32_t>((bits&sign64)>>32);
    const U64 a=bits&~sign64;
    if(!a)return SingleRound{sign,0};
    if(a==infinity)return SingleRound{sign|single_inf,0};
    if(!accept(a))return std::nullopt;
    int e=static_cast<int>(a>>52)-896; // double bias - single bias
    if(e<1)return std::nullopt; // tiny before rounding not modeled
    constexpr unsigned shift=29;
    U64 sig=((a&frac)|one)>>shift;
    const U64 remainder=a&((U64{1}<<shift)-1),half=U64{1}<<(shift-1);
    if(remainder>half||(remainder==half&&(sig&1u)))++sig;
    if(sig==(U64{1}<<24)){sig=U64{1}<<23;++e;}
    if(e>=255)return SingleRound{sign|single_inf,overflow|inexact};
    return SingleRound{sign|(static_cast<std::uint32_t>(e)<<23)|
                       static_cast<std::uint32_t>(sig&((U64{1}<<23)-1)),remainder?inexact:0u};
}
} // namespace cellseed::spu_fp
