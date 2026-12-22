#pragma once
#include <bit>
#include <cstdint>

namespace cellseed::spu_single_convert {
using U=std::uint32_t;
struct Result {U bits,flags;};
// CSFLT/CUFLT, defined scale range 0..127. Compute magnitude in unsigned
// arithmetic (INT32_MIN included), then locate the exact binary point.
// A nonzero integer scaled by a power of two can underflow, but cannot
// overflow the SPU extended single format for any defined scale.
constexpr Result to_float(U x,bool is_unsigned,unsigned scale) {
    const bool neg=!is_unsigned && (x>>31)!=0;
    const U mag=neg?0u-x:x;
    if(!mag)return {0u,0u};
    const int top=31-std::countl_zero(mag);
    const int exp=127+top-static_cast<int>(scale);
    if(exp<1)return {0u,3u}; // exact nonzero result below Smin: UNF|DIFF
    const U sig=top>23?mag>>static_cast<unsigned>(top-23):mag<<static_cast<unsigned>(23-top);
    return {(neg?0x80000000u:0u)|(static_cast<U>(exp)<<23)|(sig&0x7fffffu),0u};
}
// CFLTS/CFLTU: the scaled mathematical number truncates toward zero and
// saturates. An exponent of zero is zero, 255 is extended finite. Do
// not shift outside word width, execute a host float conversion, or set FPSCR.
constexpr U to_integer(U x,bool is_unsigned,unsigned scale) {
    const unsigned e=(x>>23)&255u;
    const bool neg=(x>>31)!=0;
    if(!e || (is_unsigned && neg))return 0u;
    const int top=static_cast<int>(e)-127+static_cast<int>(scale);
    if(top<0)return 0u;
    if(!is_unsigned && top>=31)return neg?0x80000000u:0x7fffffffu;
    if(top>=32)return 0xffffffffu; // unsigned positive overflow
    const U sig=(x&0x7fffffu)|0x800000u;
    const U mag=top>=23?sig<<static_cast<unsigned>(top-23):sig>>static_cast<unsigned>(23-top);
    return neg?0u-mag:mag;
}
} // namespace
