#pragma once
#include <array>
#include <cstdint>

namespace fused_oracle {
using U=std::uint32_t;
struct Result {U bits,flags;};
enum Op { FA,FS,FMA,FMS,FNMS };
struct Input {unsigned exp,mant;int sign;bool diff;};
inline Input decode(U x) {
    const unsigned e=(x/8388608u)%256u,frac=x%8388608u;
    return {e,e?8388608u+frac:0u,x>=2147483648u?-1:1,e==255||(!e&&frac)};
}
// Independent bit-polynomial oracle: each array slot is a *signed integer
// coefficient* of a power of two, not a packed magnitude limb. For fused
// multiplication expand individual mantissa bit pairs, never use the core's
// integer product. Euclidean carry propagation gives two's complement,
// then complement/plus-one recovers an exact magnitude if negative.
inline Result eval(Op op,U a,U b,U c) {
    const auto x=decode(a),y=decode(b),z=decode(c);
    std::array<int,577> coeff{}; // bit i has weight 2^(i-298)
    U flags=x.diff||y.diff||((op>=FMA)&&z.diff)?1u:0u;
    const auto single=[&](Input t,int polarity) {
        if(!t.exp)return;
        for(unsigned i=0;i<24;++i)if((t.mant>>i)&1u)
            coeff[t.exp+148u+i]+=polarity*t.sign;
    };
    if(op< FMA) {single(x,1);single(y,op==FS?-1:1);}
    else {
        single(z,op==FMS?-1:1);
        if(x.exp&&y.exp) {
            const int s=x.sign*y.sign*(op==FNMS?-1:1);
            for(unsigned i=0;i<24;++i)if((x.mant>>i)&1u)
                for(unsigned j=0;j<24;++j)if((y.mant>>j)&1u)
                    coeff[x.exp+y.exp-2u+i+j]+=s;
        }
    }
    for(unsigned i=0;i<576;++i) {
        int bit=coeff[i]%2;
        if(bit<0)bit+=2;
        coeff[i+1]+=(coeff[i]-bit)/2;coeff[i]=bit;
    }
    const bool neg=coeff[576]<0;
    if(neg) {
        int carry=1;
        for(unsigned i=0;i<576;++i) {
            const int t=1-coeff[i]+carry;
            coeff[i]=t%2;carry=t/2;
        }
    }
    int highest=-1;
    for(int i=575;i>=0;--i)if(coeff[static_cast<unsigned>(i)]){highest=i;break;}
    if(highest<0)return {0u,flags};
    const U sign=neg?2147483648u:0u;
    // Smin = 2^-126, Smax = (2^24-1)*2^105. The model's fixed unit
    // (2^-298) places their top bits at 172 and 426 respectively.
    if(highest<172)return {0u,flags|3u};
    if(highest>426)return {sign|2147483647u,flags|5u};
    U sig=0;
    for(int i=highest;i>highest-24;--i)sig=2u*sig+static_cast<U>(coeff[static_cast<unsigned>(i)]);
    if(highest==426) {
        flags|=1u;
        if(sig==16777215u) {
            for(int i=highest-24;i>=0;--i)if(coeff[static_cast<unsigned>(i)])
                return {sign|2147483647u,flags|4u};
        }
    }
    return {sign|static_cast<U>(highest-171)*8388608u|(sig-8388608u),flags};
}
} // namespace
