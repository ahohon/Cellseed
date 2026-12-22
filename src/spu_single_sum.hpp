#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace cellseed::spu_single_sum {
using U=std::uint32_t;
using V=std::uint64_t;
struct Result {U bits,flags;};
// All normal single inputs are integral multiples of 2^-149; exact
// two-input products of 2^-298. A 9-limb fixed unsigned magnitude in units
// of 2^-298 accommodates every product and addend (highest possible bit
// 555, including exponent 255). No host FP or unbounded allocation.
using Wide=std::array<V,9>;
struct Signed { Wide mag{}; bool negative{}; };
constexpr unsigned exponent(U x) {return (x>>23)&255u;}
constexpr U significand(U x) {return (x&0x7fffffu)|0x800000u;}
constexpr bool input_diff(U x) {return exponent(x)==255u || (!exponent(x) && (x&0x7fffffu));}
constexpr bool negative(U x) {return (x>>31)!=0;}
constexpr Wide shifted(V value,unsigned bit) {
    Wide out{};
    const unsigned i=bit/64u,n=bit%64u;
    out[i]=value<<n;
    if(n)out[i+1]=value>>(64u-n); // highest possible i=7
    return out;
}
constexpr Signed single(U x) {
    return {exponent(x)?shifted(significand(x),exponent(x)+148u):Wide{},negative(x)};
}
constexpr Signed product(U a,U b) {
    const auto mag=exponent(a)&&exponent(b)?
        shifted(V{significand(a)}*significand(b),exponent(a)+exponent(b)-2u):Wide{};
    return {mag,negative(a)!=negative(b)};
}
constexpr int compare(const Wide& a,const Wide& b) {
    for(unsigned i=9;i-->0;)if(a[i]!=b[i])return a[i]>b[i]?1:-1;
    return 0;
}
constexpr Wide add(const Wide& a,const Wide& b) {
    Wide out{};V carry=0;
    for(unsigned i=0;i<9;++i) {
        const V p=a[i]+b[i],q=p+carry;
        carry=(p<a[i] || q<p)?1u:0u;out[i]=q;
    }
    return out;
}
// Caller guarantees a>=b.
constexpr Wide sub(const Wide& a,const Wide& b) {
    Wide out{};V borrow=0;
    for(unsigned i=0;i<9;++i) {
        const V p=a[i]-b[i],q=p-borrow;
        borrow=(a[i]<b[i] || p<borrow)?1u:0u;out[i]=q;
    }
    return out;
}
constexpr Signed sum(const Signed& a,const Signed& b) {
    if(a.negative==b.negative)return {add(a.mag,b.mag),a.negative};
    const int c=compare(a.mag,b.mag);
    if(c>0)return {sub(a.mag,b.mag),a.negative};
    if(c<0)return {sub(b.mag,a.mag),b.negative};
    return {};
}
constexpr int highest(const Wide& a) {
    for(unsigned i=9;i-->0;)if(a[i])return static_cast<int>(i*64u+63u)-std::countl_zero(a[i]);
    return -1;
}
constexpr V right(const Wide& a,unsigned bit) {
    const unsigned i=bit/64u,n=bit%64u;
    return (a[i]>>n)|((n&&i<8)?a[i+1]<<(64u-n):0u);
}
constexpr bool any_below(const Wide& a,unsigned bit) {
    const unsigned i=bit/64u,n=bit%64u;
    for(unsigned j=0;j<i;++j)if(a[j])return true;
    return n && (a[i]&((V{1}<<n)-1));
}
constexpr Result pack(const Signed& a,U flags) {
    const int top=highest(a.mag);
    if(top<0)return {0u,flags}; // exact zero always positive
    if(top<172)return {0u,flags|3u}; // exact nonzero magnitude < Smin
    const U sign=a.negative?0x80000000u:0u;
    if(top>426)return {sign|0x7fffffffu,flags|5u};
    const auto shift=static_cast<unsigned>(top)-23u;
    const U sig=static_cast<U>(right(a.mag,shift)); // only the top 24 bits survive
    // Overflow is tested before truncation, including Smax+tiny.
    if(top==426 && sig==0xffffffu && any_below(a.mag,shift))
        return {sign|0x7fffffffu,flags|5u};
    if(top==426)flags|=1u;
    return {sign|(static_cast<U>(top-171)<<23)|(sig&0x7fffffu),flags};
}
constexpr Result add_sub(U a,U b,bool subtract) {
    auto t=single(b);t.negative^=subtract;
    return pack(sum(single(a),t),(input_diff(a)||input_diff(b))?1u:0u);
}
// mode 0: FMA = A*B + C; mode 1: FMS = A*B - C;
// mode 2: FNMS = C - A*B. NEVER round/saturate the intermediate product.
constexpr Result fused(U a,U b,U c,unsigned mode) {
    auto p=product(a,b),t=single(c);
    if(mode==1)t.negative=!t.negative;
    else if(mode==2)p.negative=!p.negative;
    return pack(sum(p,t),(input_diff(a)||input_diff(b)||input_diff(c))?1u:0u);
}
} // namespace
