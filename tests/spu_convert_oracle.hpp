#pragma once
#include <cmath>
#include <cstdint>
#include <limits>

namespace convert_oracle {
using U=std::uint32_t;
struct Result {U bits,flags;};
enum Op { CSFLT,CUFLT,CFLTS,CFLTU };
// Binary64 exactly represents every binary32 SPU extended encoding, all
// 32-bit integers, and scaling by 2^±127, including values above IEEE32 max.
// This mathematical test oracle is independent of the integer-only core.
static_assert(std::numeric_limits<double>::is_iec559 && std::numeric_limits<double>::digits>=53);
inline double sp_value(U x) {
    const auto e=(x/8388608u)%256u;
    if(!e)return 0.0;
    const double mag=std::ldexp(static_cast<double>(8388608u+x%8388608u),static_cast<int>(e)-150);
    return x>=2147483648u?-mag:mag;
}
inline Result eval(Op op,U x,unsigned scale) {
    if(op==CSFLT||op==CUFLT) {
        std::int64_t v=x;
        if(op==CSFLT && x>=2147483648u)v-=4294967296ll;
        const double y=std::ldexp(static_cast<double>(v),-static_cast<int>(scale));
        const double mag=std::abs(y);
        if(mag==0)return {0u,0u};
        if(mag<std::ldexp(1.0,-126))return {0u,3u};
        int exp=0;const double f=std::frexp(mag,&exp);
        const auto sig=static_cast<U>(std::ldexp(f,24));
        const U sign=y<0?2147483648u:0u;
        return {sign|static_cast<U>(exp+126)*8388608u|(sig-8388608u),0u};
    }
    const double y=std::ldexp(sp_value(x),static_cast<int>(scale));
    if(op==CFLTU) {
        if(y<=0)return {0u,0u};
        if(y>=4294967295.0)return {4294967295u,0u};
        return {static_cast<U>(y),0u};
    }
    if(y<=-2147483648.0)return {2147483648u,0u};
    if(y>=2147483647.0)return {2147483647u,0u};
    return {static_cast<U>(static_cast<std::int64_t>(y)),0u};
}
} // namespace
