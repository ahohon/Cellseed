#pragma once
#include <cmath>
#include <cstdint>
#include <limits>

namespace single_oracle {
using U=std::uint32_t;
// Independent mathematical oracle: a host binary64 significand has room for
// the exact 24-bit SPU number, and an exact 48-bit product. Even exponent 255
// is finite in binary64, and the complete product range also fits binary64.
static_assert(std::numeric_limits<double>::is_iec559 && std::numeric_limits<double>::digits>=53);
inline unsigned exponent(U x) {return (x/8388608u)%256u;}
inline double value(U x) {
    const auto e=exponent(x);
    if(!e)return 0.0;
    const double m=std::ldexp(static_cast<double>(8388608u+x%8388608u),static_cast<int>(e)-150);
    return x>=2147483648u ? -m : m;
}
struct Result {U bits,flags;};
inline Result multiply(U a,U b) {
    const auto diff=[](U x) { const auto e=exponent(x);return e==255 || (!e && x%8388608u); };
    U flags=diff(a)||diff(b)?1u:0u;
    const double product=value(a)*value(b), mag=std::abs(product);
    if(!mag)return {0u,flags};
    const U sign=product<0?2147483648u:0u;
    const double smin=std::ldexp(1.0,-126), smax=std::ldexp(16777215.0,105);
    if(mag<smin) return {0u,flags|3u};
    if(mag>smax) return {sign|2147483647u,flags|5u};
    int exp=0;
    const double frac=std::frexp(mag,&exp);
    const auto biased=static_cast<U>(exp+126);
    const auto sig=static_cast<U>(std::ldexp(frac,24)); // truncate positive
    if(biased==255) flags|=1u;
    return {sign|biased*8388608u|(sig-8388608u),flags};
}
} // namespace
