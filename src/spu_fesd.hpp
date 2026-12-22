#pragma once
#include <cstdint>
#include <optional>

namespace cellseed::spu_fp {
// Choose default QNaN only under the explicit implementation policy.
// Denormals remain outside these selected NaN policies.
constexpr bool is_positive_noncanonical_quiet_nan(std::uint32_t bits) noexcept {
    return bits>0x7fc00000u && bits<=0x7fffffffu;
}
constexpr bool is_positive_signaling_nan(std::uint32_t bits) noexcept {
    return bits>0x7f800000u && bits<0x7fc00000u;
}
constexpr bool is_negative_noncanonical_quiet_nan(std::uint32_t bits) noexcept {
    return bits>0xffc00000u;
}
constexpr bool is_negative_signaling_nan(std::uint32_t bits) noexcept {
    return bits>0xff800000u&&bits<0xffc00000u;
}
// IBM SPU ISA 1.2 §§9.2,9.2.1, p225: exact IEEE binary32 widening.
// Only signed normals/zeros/infinities and positive canonical quiet NaN.
// No rounding bits discarded; no status change for these input classes.
constexpr std::optional<std::uint64_t> extend_single(std::uint32_t bits) noexcept {
    using U64=std::uint64_t;
    constexpr U64 double_inf=U64{0x7ff}<<52;
    const auto sign=U64{bits&0x80000000u}<<32;
    const auto a=bits&0x7fffffffu;
    if(!a)return sign;
    if(a==0x7f800000u)return sign|double_inf;
    if(bits==0x7fc00000u)return U64{0x7ff8'0000'0000'0000};
    const auto e=a>>23;
    if(!e||e==255)return std::nullopt; // other NaN/denormal input policy unmodeled
    return sign|(U64{e+896u}<<52)|(U64{a&0x007fffffu}<<29);
}
} // namespace cellseed::spu_fp
