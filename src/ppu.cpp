#include "cellseed/cpu.hpp"

#include <bit>
#include <stdexcept>

namespace cellseed {
namespace {
// Return the sign extension in unsigned representation; additions wrap modulo 2^64.
constexpr std::uint64_t sext(std::uint32_t word, unsigned bits) {
    const auto sign = std::uint64_t{1} << (bits - 1);
    const auto mask = (sign << 1) - 1;
    return ((word & mask) ^ sign) - sign;
}
// Upper half of unsigned 64x64 product, using only portable 32x32 -> 64 limbs.
constexpr std::uint64_t mul_high(std::uint64_t a, std::uint64_t b) {
    const auto al = a & UINT32_MAX, ah = a >> 32;
    const auto bl = b & UINT32_MAX, bh = b >> 32;
    const auto middle = ah * bl + ((al * bl) >> 32);
    const auto cross = al * bh + (middle & UINT32_MAX);
    return ah * bh + (middle >> 32) + (cross >> 32);
}
// Power ISA 2.03 Book I, 4.6.2: LFS promotes binary32 to binary64 without
// arithmetic or quieting signaling NaNs. Never convert through host FP.
constexpr std::uint64_t fp_load_single(std::uint32_t word) {
    const auto sign = std::uint64_t{word >> 31} << 63;
    const auto exp = (word >> 23) & 255u;
    const auto frac = word & 0x7fffffu;
    if (exp == 255) return sign | (std::uint64_t{2047} << 52) | (std::uint64_t{frac} << 29);
    if (exp) return sign | (std::uint64_t{exp + 896} << 52) | (std::uint64_t{frac} << 29);
    if (!frac) return sign;
    // Normalize single subnormal into exact, representable double normal.
    const unsigned shift = static_cast<unsigned>(std::countl_zero(frac)) - 8u;
    return sign | (std::uint64_t{897u - shift} << 52) | ((std::uint64_t{frac} << (29u + shift)) & 0x000fffffffffffffull);
}
// Book I, 4.6.3: STFS is a bit conversion, not round-to-single. The
// unrepresentably tiny magnitude case has undefined result; explicitly stop.
constexpr std::optional<std::uint32_t> fp_store_single(std::uint64_t bits) {
    const unsigned exp = static_cast<unsigned>((bits >> 52) & 2047u);
    if (exp > 896 || (bits << 1) == 0)
        return static_cast<std::uint32_t>(((bits >> 32) & 0xc0000000u) | ((bits >> 29) & 0x3fffffffu));
    if (exp >= 874) {
        const auto frac = (bits & 0x000fffffffffffffull) | 0x0010000000000000ull;
        return static_cast<std::uint32_t>(((bits >> 32) & 0x80000000u) | (frac >> (926u - exp)));
    }
    return std::nullopt;
}
// Restricted FMULS: round-to-nearest/even, IEEE mode, all exceptions disabled.
// Exactly representable binary32 operands only; compute 24x24 in integers.
struct FpResult { std::uint32_t word, exceptions; bool rounded, inexact; };
constexpr FpResult fp_muls(std::uint32_t a, std::uint32_t b) {
    constexpr std::uint32_t ox=0x10000000u, ux=0x08000000u, xx=0x02000000u;
    constexpr std::uint32_t snan=0x01000000u, imz=0x00100000u;
    constexpr std::uint32_t sign_mask=0x80000000u, inf=0x7f800000u, frac_mask=0x7fffffu, quiet=0x400000u;
    const auto am=a & ~sign_mask, bm=b & ~sign_mask, sign=(a ^ b) & sign_mask;
    const auto ae=am>>23, be=bm>>23;
    if (am>inf || bm>inf) {
        const bool signaling=(am>inf && !(a&quiet)) || (bm>inf && !(b&quiet));
        return {(am>inf?a:b)|quiet, signaling?snan:0u, false, false};
    }
    if ((am==inf && bm==0) || (bm==inf && am==0)) return {inf|quiet, imz, false, false};
    if (am==inf || bm==inf) return {sign|inf, 0, false, false};
    if (!am || !bm) return {sign, 0, false, false};
    const std::uint64_t af=(am&frac_mask)|(ae?0x800000u:0), bf=(bm&frac_mask)|(be?0x800000u:0);
    const auto product=af*bf;
    // value = product * 2^scale; find leading exponent before rounding.
    const int scale=static_cast<int>(ae?ae:1u)+static_cast<int>(be?be:1u)-300;
    const int top=63-static_cast<int>(std::countl_zero(product));
    int exp=scale+top;
    const bool tiny=exp < -126;
    const int shift=tiny ? -149-scale : top-23;
    std::uint64_t q=0;
    bool inexact=false, rounded=false;
    if (shift <= 0) q=product<<(-shift);
    else if (shift >= 64) inexact=true;
    else {
        q=product>>shift;
        const auto half=std::uint64_t{1}<<(shift-1), rem=product&((half<<1)-1);
        inexact=rem!=0;
        rounded=rem>half || (rem==half && (q&1));
        if (rounded) ++q;
    }
    if (tiny) {
        // q is the subnormal's integer fraction; rounding may produce smallest normal.
        return {sign | static_cast<std::uint32_t>(q), inexact?(ux|xx):0u, rounded, inexact};
    }
    if (q==(std::uint64_t{1}<<24)) {q>>=1; ++exp;}
    if (exp>127) return {sign|inf, ox|xx, false, true}; // FR architecturally undefined, choose zero.
    return {sign | (static_cast<std::uint32_t>(exp+127)<<23) | (static_cast<std::uint32_t>(q)&frac_mask),
            inexact?xx:0u, rounded, inexact};
}
// Restricted scalar add/subtract and conversion, nearest-even IEEE with disabled exceptions.
// Keep integer significands and sticky information; never use host floating arithmetic.
struct FpFormat {
    unsigned fraction, exponent_bits;
    int bias;
    constexpr std::uint64_t hidden() const {return std::uint64_t{1}<<fraction;}
    constexpr std::uint64_t sign() const {return std::uint64_t{1}<<(fraction+exponent_bits);}
    constexpr std::uint64_t infinity() const {return sign()-hidden();}
};
constexpr FpFormat binary32{23,8,127}, binary64{52,11,1023};
struct FpRawResult {std::uint64_t bits; std::uint32_t exceptions; bool rounded, inexact;};
constexpr std::uint64_t right_jam(std::uint64_t x,unsigned n) {
    if (!n) return x;
    if (n>=64) return x!=0;
    return (x>>n)|std::uint64_t((x&((std::uint64_t{1}<<n)-1))!=0);
}
struct RoundInt {std::uint64_t value;bool rounded,inexact;};
// Round an exact unsigned magnitude divided by 2^shift, or shifted left if shift<=0.
// Callers ensure any left shift fits (sig width is at most the target precision).
constexpr RoundInt fp_round_int(std::uint64_t magnitude,int shift,bool toward_zero=false) {
    if (shift<=0) return {magnitude<<(-shift),false,false};
    const auto q=shift>=64?0:magnitude>>shift;
    const auto rem=shift>=64?magnitude:magnitude&((std::uint64_t{1}<<shift)-1);
    bool inc=false;
    if(!toward_zero && shift<=64){
        const auto half=std::uint64_t{1}<<(shift-1);
        inc=rem>half||(rem==half&&(q&1u)!=0);
    }
    return {q+unsigned(inc),inc,rem!=0};
}
// value = (-1)^negative * sig * 2^scale. If sig carries an aligned jam
// bit, the final precision reduction has guard/round/sticky information.
constexpr FpRawResult fp_round_format(std::uint64_t sig,int scale,bool negative,FpFormat fmt) {
    const auto sign=negative?fmt.sign():0;
    if(!sig)return {sign,0,false,false};
    const int top=63-static_cast<int>(std::countl_zero(sig));
    int exp=scale+top;
    const bool tiny=exp<1-fmt.bias;
    const int shift=tiny?1-fmt.bias-static_cast<int>(fmt.fraction)-scale:top-static_cast<int>(fmt.fraction);
    auto rounded=fp_round_int(sig,shift);
    if(tiny) return {sign|rounded.value,rounded.inexact?0x0a000000u:0u,rounded.rounded,rounded.inexact};
    if(rounded.value==fmt.hidden()*2u){rounded.value>>=1;++exp;}
    // FR is undefined for disabled overflow. Choose magnitude increase to infinity.
    if(exp>fmt.bias)return {sign|fmt.infinity(),0x12000000u,true,true};
    return {sign|(std::uint64_t(exp+fmt.bias)<<fmt.fraction)|(rounded.value&(fmt.hidden()-1u)),
            rounded.inexact?0x02000000u:0u,rounded.rounded,rounded.inexact};
}
// Vector floating point has its own rounding modes and VSCR.NJ, independent of FPSCR.
constexpr std::uint32_t vmx_flush_input(std::uint32_t x,bool nj) {
    return nj && !(x&0x7f800000u)?x&0x80000000u:x;
}
constexpr std::uint32_t vmx_round_integral(std::uint32_t x,unsigned xo) {
    const auto sign=x&0x80000000u, mag=x&0x7fffffffu;
    if(mag>0x7f800000u)return x|0x00400000u;
    if(!mag||mag>=0x4b000000u)return x; // zero, already integral, infinity
    const int exp=static_cast<int>(mag>>23)-127;
    const auto sig=std::uint64_t{mag&0x7fffffu}|(exp==-127?0u:0x800000u);
    const auto r=fp_round_int(sig,23-(exp==-127?-126:exp),xo!=522);
    const auto value=r.value+unsigned(r.inexact&&((xo==650&&!sign)||(xo==714&&sign)));
    return static_cast<std::uint32_t>(fp_round_format(value,0,sign!=0,binary32).bits);
}
constexpr std::uint32_t vmx_to_fixed(std::uint32_t x,unsigned scale,bool signed_result,bool& sat) {
    const bool neg=(x>>31)!=0;
    const auto mag=x&0x7fffffffu;
    if(mag>0x7f800000u||!mag)return 0;
    const std::uint64_t limit=signed_result?(neg?0x80000000u:0x7fffffffu):(neg?0u:UINT32_MAX);
    const int exp=static_cast<int>(mag>>23)-127+static_cast<int>(scale);
    if(exp<0)return 0;
    if(exp>31){sat=true;return neg?static_cast<std::uint32_t>(0-limit):static_cast<std::uint32_t>(limit);}
    const auto value=fp_round_int(std::uint64_t{(mag&0x7fffffu)|0x800000u},23-exp,true).value;
    if(value>limit){sat=true;return neg?static_cast<std::uint32_t>(0-limit):static_cast<std::uint32_t>(limit);}
    return static_cast<std::uint32_t>(neg?0-value:value);
}
// Estimate values are implementation-dependent except the explicitly specified ISA cases.
constexpr bool vmx_estimate_exact(std::uint32_t x,unsigned xo,std::uint32_t& result) {
    constexpr std::uint32_t inf=0x7f800000u;
    const auto sign=x&0x80000000u, mag=x&0x7fffffffu;
    if(mag>inf){result=x|0x00400000u;return true;}
    if(xo==266){ // reciprocal
        if(mag==0){result=sign|inf;return true;}
        if(mag==inf){result=sign;return true;}
    }else if(xo==330){ // reciprocal square root
        if(mag==0){result=sign|inf;return true;}
        if(sign){result=0x7fc00000u;return true;}
        if(mag==inf){result=0;return true;}
    }else if(xo==394){ // base 2 exponent: only documented exact special values
        if(mag==0){result=0x3f800000u;return true;}
        if(mag==inf){result=sign?0u:inf;return true;}
    }else{ // log2: also exact for x=2^y, -149 <= y <= 127
        if(mag==0){result=0xff800000u;return true;}
        if(sign){result=0x7fc00000u;return true;}
        if(mag==inf){result=inf;return true;}
        const unsigned frac=mag&0x7fffffu, exp=mag>>23;
        if((exp&&!frac)||(!exp&&std::has_single_bit(frac))){
            const int y=exp?static_cast<int>(exp)-127:static_cast<int>(std::countr_zero(frac))-149;
            result=static_cast<std::uint32_t>(fp_round_format(static_cast<std::uint64_t>(y<0?-y:y),0,y<0,binary32).bits);
            return true;
        }
    }
    return false;
}
// Analytically bounded estimate (not a Cell coefficient table). Positive
// normal binary32 x implies 2^-64 < 1/sqrt(x) <= 2^63, always normal.
// Compare x*y*y to 1 exactly with integer significands (24x25x25 bits
// at most) and separate binary exponents, no float/sqrt host arithmetic.
constexpr int vmx_rsqrt_compare(std::uint32_t x,std::uint64_t y_sig,int y_scale) {
    const auto x_sig=std::uint64_t{(x&0x7fffffu)|0x800000u};
    const int x_scale=static_cast<int>(x>>23)-150;
    const auto y_sq=y_sig*y_sig;
    const auto lo=x_sig*y_sq,hi=mul_high(x_sig,y_sq);
    const int top=hi?127-static_cast<int>(std::countl_zero(hi)):63-static_cast<int>(std::countl_zero(lo));
    const int exp=top+x_scale+2*y_scale;
    if(exp!=0)return exp<0?-1:1;
    // Leading bit equal to unity; exact equality only for a power of two.
    return (hi?(lo==0&&std::has_single_bit(hi)):std::has_single_bit(lo))?0:1;
}
constexpr std::optional<std::uint32_t> vmx_analytical_vrsqrte(std::uint32_t x) {
    if(x<0x00800000u||x>=0x7f800000u)return std::nullopt;
    const auto sig=[](std::uint32_t y){return std::uint64_t{(y&0x7fffffu)|0x800000u};};
    const auto scale=[](std::uint32_t y){return static_cast<int>(y>>23)-150;};
    const auto compare=[&](std::uint32_t y){return vmx_rsqrt_compare(x,sig(y),scale(y));};
    // Lower bound is 2^-64, upper bound 2^63. Binary32 encodings order
    // positive normals; find the largest representable result <= ideal.
    std::uint32_t low=0x1f800000u,high=0x5f000000u;
    if(compare(low)>0||compare(high)<0)return std::nullopt; // guard proof assumptions
    while(low<high){
        const auto mid=low+(high-low+1u)/2u;
        if(compare(mid)<=0)low=mid;else high=mid-1u;
    }
    if(compare(low)==0)return low;
    if(low==0x5f000000u)return std::nullopt;
    high=low+1u;
    const auto ls=scale(low),hs=scale(high);
    if(hs<ls||hs-ls>1)return std::nullopt;
    const auto midpoint_sig=sig(low)+(sig(high)<<(hs-ls));
    const int midpoint_cmp=vmx_rsqrt_compare(x,midpoint_sig,ls-1);
    // Nearest-even binary32; relative error <= 2^-24, strictly within
    // architectural estimate bound 2^-12. Still hardware-uncalibrated.
    return (midpoint_cmp<0||(midpoint_cmp==0&&(low&1u)))?high:low;
}
// Analytically bounded VREFP: positive normal x whose mathematical
// reciprocal is also normal (2^-126 <= x <= 2^126). Compare x*y to unity
// exactly with <=49-bit products; no host FP and no hardware calibration.
constexpr int vmx_recip_compare(std::uint32_t x,std::uint64_t y_sig,int y_scale) {
    const auto x_sig=std::uint64_t{(x&0x7fffffu)|0x800000u};
    const auto product=x_sig*y_sig;
    const int top=63-static_cast<int>(std::countl_zero(product));
    const int exp=top+static_cast<int>(x>>23)-150+y_scale;
    if(exp!=0)return exp<0?-1:1;
    return std::has_single_bit(product)?0:1;
}
constexpr std::optional<std::uint32_t> vmx_analytical_vrefp(std::uint32_t x) {
    if(x<0x00800000u||x>0x7e800000u)return std::nullopt;
    const auto sig=[](std::uint32_t y){return std::uint64_t{(y&0x7fffffu)|0x800000u};};
    const auto scale=[](std::uint32_t y){return static_cast<int>(y>>23)-150;};
    const auto compare=[&](std::uint32_t y){return vmx_recip_compare(x,sig(y),scale(y));};
    std::uint32_t low=0x00800000u,high=0x7e800000u;
    if(compare(low)>0||compare(high)<0)return std::nullopt;
    while(low<high){const auto mid=low+(high-low+1u)/2u;if(compare(mid)<=0)low=mid;else high=mid-1u;}
    if(compare(low)==0)return low;
    if(low==0x7e800000u)return std::nullopt;
    high=low+1u;const int ls=scale(low),hs=scale(high);
    if(hs<ls||hs-ls>1)return std::nullopt;
    const auto midpoint_sig=sig(low)+(sig(high)<<(hs-ls));
    const int midpoint_cmp=vmx_recip_compare(x,midpoint_sig,ls-1);
    return (midpoint_cmp<0||(midpoint_cmp==0&&(low&1u)))?high:low;
}
// Exact 576-bit fixed binary grid for VMX binary32 addition and fused
// multiply-add: bit 0 represents 2^-298, covering every finite product
// and addend (maximum occupied bit 553). No host FP rounding or exceptions.
using VmxGrid=std::array<std::uint64_t,9>;
constexpr VmxGrid vmx_grid(std::uint64_t sig,unsigned shift) {
    VmxGrid g{};
    const unsigned i=shift/64,b=shift%64;
    g[i]=sig<<b;
    if(b&&i+1<g.size())g[i+1]=sig>>(64-b);
    return g;
}
constexpr int vmx_grid_cmp(const VmxGrid& a,const VmxGrid& b) {
    for(unsigned i=static_cast<unsigned>(a.size());i>0;--i){
        if(a[i-1]!=b[i-1])return a[i-1]>b[i-1]?1:-1;
    }
    return 0;
}
constexpr VmxGrid vmx_grid_combine(const VmxGrid& a,const VmxGrid& b,bool subtract) {
    VmxGrid r{};
    bool carry=false;
    for(unsigned i=0;i<r.size();++i){
        if(subtract){
            const auto v=a[i]-b[i];
            r[i]=v-carry;
            carry=a[i]<b[i]||(carry&&v==0);
        }else{
            const auto v=a[i]+b[i];
            r[i]=v+carry;
            carry=v<a[i]||(carry&&r[i]==0);
        }
    }
    return r;
}
constexpr std::uint32_t vmx_grid_round(const VmxGrid& g,bool neg,bool nj) {
    int high=-1;
    for(unsigned i=static_cast<unsigned>(g.size());i>0;--i)if(g[i-1]){
        high=static_cast<int>(64*i-1u)-static_cast<int>(std::countl_zero(g[i-1]));break;
    }
    // NJ tests the unrounded magnitude (ISA 5.6.2.6), including a value
    // just below minimum normal which would otherwise round up to normal.
    if(high<0||(nj&&high<172))return neg?0x80000000u:0u;
    const unsigned cut=high>60?static_cast<unsigned>(high-60):0;
    const unsigned i=cut/64,b=cut%64;
    auto sig=g[i]>>b;
    if(b&&i+1<g.size())sig|=g[i+1]<<(64-b);
    bool sticky=b&&(g[i]&((std::uint64_t{1}<<b)-1u))!=0;
    for(unsigned j=0;j<i;++j)sticky|=g[j]!=0;
    if(sticky)sig|=1u;
    return static_cast<std::uint32_t>(fp_round_format(sig,static_cast<int>(cut)-298,neg,binary32).bits);
}
constexpr std::uint32_t vmx_fp_arith(std::uint32_t a,std::uint32_t b,std::uint32_t c,unsigned xo,bool nj) {
    // VX: a +/- b. VA: a*c + b or -(a*c - b). NaN precedence is VRA,
    // VRB, VRC (addend before second multiplicand); never negate a NaN.
    constexpr std::uint32_t sign=0x80000000u,inf=0x7f800000u,qnan=0x7fc00000u;
    const bool mul=xo==46||xo==47,sub=xo==74||xo==47,negate=xo==47;
    a=vmx_flush_input(a,nj);b=vmx_flush_input(b,nj);c=vmx_flush_input(c,nj);
    const auto ma=a&~sign,mb=b&~sign,mc=c&~sign;
    if(ma>inf)return a|0x00400000u;
    if(mb>inf)return b|0x00400000u;
    if(mul&&mc>inf)return c|0x00400000u;
    const bool na=((a^(mul?c:0))&sign)!=0,nb=((b^(sub?sign:0))&sign)!=0;
    if(mul&&((ma==inf&&!mc)||(mc==inf&&!ma)))return qnan;
    const bool inta=ma==inf||(mul&&mc==inf),intb=mb==inf;
    if(inta&&intb&&na!=nb)return qnan;
    if(inta||intb)return ((inta?na:nb)!=negate?sign:0u)|inf;
    const auto sig=[](std::uint32_t x)->std::uint64_t{return (x&0x7fffffu)|((x>>23)?0x800000u:0u);};
    const auto exp=[](std::uint32_t x)->int{return (x>>23?static_cast<int>(x>>23):1)-150;};
    const auto ag=mul?vmx_grid(sig(ma)*sig(mc),static_cast<unsigned>(exp(ma)+exp(mc)+298)):
                      vmx_grid(sig(ma),static_cast<unsigned>(exp(ma)+298));
    const auto bg=vmx_grid(sig(mb),static_cast<unsigned>(exp(mb)+298));
    const int cmp=vmx_grid_cmp(ag,bg);
    const bool different=na!=nb;
    if(different&&cmp==0)return negate?sign:0u; // exact cancellation, RN-even
    const auto sum=cmp>=0?vmx_grid_combine(ag,bg,different):vmx_grid_combine(bg,ag,different);
    const bool sn=(cmp>=0?na:nb)!=negate;
    return vmx_grid_round(sum,sn,nj);
}
// IEEE binary32 numerical ordering from raw encodings. Unordered is
// independent of host NaN behavior. Signed zeros compare equal.
constexpr int vmx_fp_compare(std::uint32_t a,std::uint32_t b) {
    constexpr std::uint32_t sign=0x80000000u,inf=0x7f800000u;
    const auto ma=a&~sign,mb=b&~sign;
    if(ma>inf||mb>inf)return 2;
    if(a==b||(!ma&&!mb))return 0;
    if((a^b)&sign)return a&sign?-1:1;
    return a&sign?(ma>mb?-1:1):(ma<mb?-1:1);
}
constexpr FpRawResult fp_add(std::uint64_t a,std::uint64_t b,FpFormat fmt,bool subtract) {
    const auto sign=fmt.sign(), inf=fmt.infinity(), quiet=fmt.hidden()/2;
    const auto orig_a=a&~sign,orig_b=b&~sign;
    // Rule for NaN propagation applies before negating FRB during subtraction.
    if(orig_a>inf||orig_b>inf){
        const bool signaling=(orig_a>inf&&!(a&quiet))||(orig_b>inf&&!(b&quiet));
        return {(orig_a>inf?a:b)|quiet,signaling?0x01000000u:0u,false,false};
    }
    if(subtract)b^=sign;
    if(orig_a==inf||orig_b==inf){
        if(orig_a==inf&&orig_b==inf&&((a^b)&sign))return {inf|quiet,0x00800000u,false,false};
        return {orig_a==inf?a:b,0,false,false};
    }
    if(!orig_a&&!orig_b)return {a&b&sign,0,false,false};
    if(!orig_a)return {b,0,false,false};
    if(!orig_b)return {a,0,false,false};
    // Align smaller magnitude using three guard bits and right-jam. Sorting by
    // positive IEEE encoding also sorts finite magnitudes, including subnormals.
    if(orig_a<orig_b){const auto t=a;a=b;b=t;}
    const auto ma=a&~sign,mb=b&~sign;
    const auto field_a=static_cast<int>(ma>>fmt.fraction),field_b=static_cast<int>(mb>>fmt.fraction);
    const int ea=field_a?field_a:1,eb=field_b?field_b:1;
    const auto sa=((ma&(fmt.hidden()-1))|(field_a?fmt.hidden():0))<<3;
    const auto sb=right_jam(((mb&(fmt.hidden()-1))|(field_b?fmt.hidden():0))<<3,static_cast<unsigned>(ea-eb));
    const auto sum=((a^b)&sign)?sa-sb:sa+sb;
    if(!sum)return {0,0,false,false}; // exact cancellation in RN nearest
    return fp_round_format(sum,ea-fmt.bias-static_cast<int>(fmt.fraction)-3,(a&sign)!=0,fmt);
}
constexpr FpRawResult fp_div(std::uint64_t a,std::uint64_t b,FpFormat fmt) {
    const auto sign=fmt.sign(),inf=fmt.infinity(),quiet=fmt.hidden()/2;
    const auto ma=a&~sign,mb=b&~sign,out_sign=(a^b)&sign;
    if(ma>inf||mb>inf){
        const bool signaling=(ma>inf&&!(a&quiet))||(mb>inf&&!(b&quiet));
        return {(ma>inf?a:b)|quiet,signaling?0x01000000u:0u,false,false};
    }
    if(ma==inf&&mb==inf)return {inf|quiet,0x00400000u,false,false};
    if(!ma&&!mb)return {inf|quiet,0x00200000u,false,false};
    if(ma==inf)return {out_sign|inf,0,false,false};
    if(!mb)return {out_sign|inf,0x04000000u,false,false};
    if(!ma||mb==inf)return {out_sign,0,false,false};
    const auto field_a=static_cast<int>(ma>>fmt.fraction),field_b=static_cast<int>(mb>>fmt.fraction);
    auto sa=(ma&(fmt.hidden()-1u))|(field_a?fmt.hidden():0u);
    auto sb=(mb&(fmt.hidden()-1u))|(field_b?fmt.hidden():0u);
    const int shift_a=static_cast<int>(fmt.fraction)-(63-static_cast<int>(std::countl_zero(sa)));
    const int shift_b=static_cast<int>(fmt.fraction)-(63-static_cast<int>(std::countl_zero(sb)));
    sa<<=shift_a;sb<<=shift_b;
    int exp=(field_a?field_a:1)-(field_b?field_b:1)-shift_a+shift_b;
    if(sa<sb){sa<<=1;--exp;}
    // Restoring long division of normalized significands, keeping exactly
    // target precision + guard/round/sticky; remainder determines sticky.
    std::uint64_t quotient=1, remainder=sa-sb;
    for(unsigned i=0;i<fmt.fraction+3u;++i){
        remainder<<=1;quotient<<=1;
        if(remainder>=sb){remainder-=sb;quotient|=1;}
    }
    if(remainder)quotient|=1;
    return fp_round_format(quotient,exp-static_cast<int>(fmt.fraction)-3,out_sign!=0,fmt);
}
// IEEE square root in the restricted nearest-even, disabled-exception profile.
// Restoring integer square root of the normalized, even-exponent significand;
// pair extraction avoids materializing a >64-bit radicand. The exact remainder
// determines sticky, then fp_round_format performs the only final rounding.
constexpr FpRawResult fp_sqrt(std::uint64_t raw,FpFormat fmt) {
    const auto sign=fmt.sign(),inf=fmt.infinity(),quiet=fmt.hidden()/2;
    const auto mag=raw&~sign;
    if(mag>inf)return {raw|quiet,(mag&quiet)?0u:0x01000000u,false,false};
    if(!mag)return {raw,0,false,false}; // signed zero is preserved.
    if(raw&sign)return {inf|quiet,0x200u,false,false}; // VXSQRT incl -infinity.
    if(mag==inf)return {raw,0,false,false};
    const int field=static_cast<int>(mag>>fmt.fraction);
    auto sig=(mag&(fmt.hidden()-1u))|(field?fmt.hidden():0u);
    const int normalize=static_cast<int>(fmt.fraction)-(63-static_cast<int>(std::countl_zero(sig)));
    int exp=(field?field:1)-fmt.bias-normalize;
    sig<<=normalize;
    if(exp%2!=0){sig<<=1;--exp;}
    // radicand = sig << (fraction+6) (at most 112 bits for binary64).
    // floor(sqrt(radicand)) has fraction+4 significant bits, incl GRS.
    const unsigned shift=fmt.fraction+6u;
    const auto bit=[sig,shift](unsigned i){return i>=shift&&i-shift<64u?(sig>>(i-shift))&1u:0u;};
    std::uint64_t root=0,rem=0;
    for(unsigned pairs=fmt.fraction+4u;pairs!=0;--pairs){
        const unsigned j=(pairs-1u)*2u;
        rem=(rem<<2)|(bit(j+1u)<<1)|bit(j);
        const auto trial=(root<<2)|1u;
        root<<=1;
        if(rem>=trial){rem-=trial;root|=1u;}
    }
    if(rem)root|=1u;
    return fp_round_format(root,exp/2-static_cast<int>(fmt.fraction)-3,false,fmt);
}
constexpr FpRawResult fp_mul_double(std::uint64_t a,std::uint64_t b) {
    constexpr auto fmt=binary64;
    const auto sign=fmt.sign(), inf=fmt.infinity(), quiet=fmt.hidden()/2;
    const auto ma=a&~sign,mb=b&~sign;
    const auto out_sign=(a^b)&sign;
    if(ma>inf||mb>inf){
        const bool signaling=(ma>inf&&!(a&quiet))||(mb>inf&&!(b&quiet));
        return {(ma>inf?a:b)|quiet,signaling?0x01000000u:0u,false,false};
    }
    if((ma==inf&&!mb)||(mb==inf&&!ma))return {inf|quiet,0x00100000u,false,false};
    if(ma==inf||mb==inf)return {out_sign|inf,0,false,false};
    if(!ma||!mb)return {out_sign,0,false,false};
    const int ea=static_cast<int>(ma>>52),eb=static_cast<int>(mb>>52);
    const auto sa=(ma&(fmt.hidden()-1u))|(ea?fmt.hidden():0u);
    const auto sb=(mb&(fmt.hidden()-1u))|(eb?fmt.hidden():0u);
    const auto lo=sa*sb,hi=mul_high(sa,sb);
    const int top=hi?127-static_cast<int>(std::countl_zero(hi)):63-static_cast<int>(std::countl_zero(lo));
    // Keep 53 significant bits + 3 guard/round/sticky bits of exact 106-bit product.
    const unsigned shift=top>55?static_cast<unsigned>(top-55):0;
    const auto sig=shift?((hi<<(64u-shift))|(lo>>shift)|std::uint64_t((lo&((std::uint64_t{1}<<shift)-1))!=0)):lo;
    const int scale=(ea?ea:1)+(eb?eb:1)-2*(fmt.bias+52)+static_cast<int>(shift);
    return fp_round_format(sig,scale,out_sign!=0,fmt);
}
// Exact finite fused multiply-add, nearest-even IEEE mode.
// Inputs are binary64 encodings; the final format is binary64 or binary32.
// A fixed 4224-bit magnitude grid has unit 2^-2148, enough for every
// finite binary64 product (maximum occupied bit 4195) plus addend.
// No intermediate rounding. Tiny/overflow results and nonfinite inputs
// are outside this bounded profile, and must leave all state untouched.
constexpr std::optional<FpRawResult> fp_fused_madd(std::uint64_t a,std::uint64_t c,std::uint64_t b,FpFormat target) {
    constexpr auto fmt=binary64;
    const auto sign=fmt.sign(),inf=fmt.infinity(),mask=fmt.hidden()-1u;
    const auto ma=a&~sign,mc=c&~sign,mb=b&~sign;
    if(ma>=inf||mc>=inf||mb>=inf)return std::nullopt;
    const auto sig=[mask](std::uint64_t x){return (x&mask)|((x>>52)?(mask+1u):0u);};
    const auto scale=[](std::uint64_t x){const int e=static_cast<int>(x>>52);return (e?e:1)-1075;};
    using Grid=std::array<std::uint64_t,66>;
    const auto insert=[](Grid& g,std::uint64_t word,unsigned shift){
        const unsigned i=shift/64,bits=shift%64;
        g[i]|=word<<bits;
        if(bits&&i+1<g.size())g[i+1]|=word>>(64-bits);
    };
    Grid prod{},addend{};
    const auto sa=sig(ma),sc=sig(mc),sb=sig(mb);
    const auto offset=static_cast<unsigned>(scale(ma)+scale(mc)+2148);
    insert(prod,sa*sc,offset);insert(prod,mul_high(sa,sc),offset+64);
    insert(addend,sb,static_cast<unsigned>(scale(mb)+2148));
    const bool pn=((a^c)&sign)!=0,bn=(b&sign)!=0;
    int cmp=0;
    for(unsigned i=static_cast<unsigned>(prod.size());i>0;--i)if(prod[i-1]!=addend[i-1]){
        cmp=prod[i-1]>addend[i-1]?1:-1;break;
    }
    if(pn!=bn&&cmp==0)return FpRawResult{0,0,false,false};
    const auto& lhs=cmp>=0?prod:addend;const auto& rhs=cmp>=0?addend:prod;
    const bool negative=cmp>=0?pn:bn,subtract=pn!=bn;
    Grid result{};bool carry=false;
    for(unsigned i=0;i<result.size();++i){
        if(subtract){const auto v=lhs[i]-rhs[i];result[i]=v-carry;carry=lhs[i]<rhs[i]||(carry&&v==0);}
        else{const auto v=lhs[i]+rhs[i];result[i]=v+carry;carry=v<lhs[i]||(carry&&result[i]==0);}
    }
    int high=-1;
    for(unsigned i=static_cast<unsigned>(result.size());i>0;--i)if(result[i-1]){
        high=static_cast<int>(64*i-1u)-static_cast<int>(std::countl_zero(result[i-1]));break;
    }
    if(high<0)return FpRawResult{negative?target.sign():0,0,false,false};
    if(high-2148 < 1-target.bias || high-2148 > target.bias)return std::nullopt;
    // Keep at least 53 bits plus guard/round/sticky; jam only after the
    // exact signed add, so even catastrophic product cancellation is exact.
    const unsigned cut=static_cast<unsigned>(high-60),i=cut/64,bits=cut%64;
    auto rounded_sig=result[i]>>bits;
    if(bits&&i+1<result.size())rounded_sig|=result[i+1]<<(64-bits);
    bool sticky=bits&&(result[i]&((std::uint64_t{1}<<bits)-1u))!=0;
    for(unsigned j=0;j<i;++j)sticky|=result[j]!=0;
    if(sticky)rounded_sig|=1u;
    const auto r=fp_round_format(rounded_sig,static_cast<int>(cut)-2148,negative,target);
    if(r.exceptions&~0x02000000u)return std::nullopt;
    return r;
}
constexpr FpRawResult fp_round_single(std::uint64_t value) {
    const bool negative=(value>>63)!=0;
    const auto mag=value&~binary64.sign();
    const auto sign=negative?binary32.sign():0;
    if(mag>=binary64.infinity()){
        if(mag==binary64.infinity())return {sign|binary32.infinity(),0,false,false};
        const auto payload=(mag&(binary64.hidden()-1u))>>29;
        return {sign|binary32.infinity()|payload|binary32.hidden()/2,
                (mag&(binary64.hidden()/2))?0u:0x01000000u,false,false};
    }
    const int field=static_cast<int>(mag>>52), exp=field?field:1;
    const auto sig=(mag&(binary64.hidden()-1u))|(field?binary64.hidden():0u);
    return fp_round_format(sig,exp-1023-52,negative,binary32);
}
constexpr FpRawResult fp_from_int(std::uint64_t bits) {
    const bool negative=(bits>>63)!=0;
    return fp_round_format(negative?-bits:bits,0,negative,binary64);
}
constexpr FpRawResult fp_to_int(std::uint64_t bits,bool word,bool toward_zero) {
    const bool negative=(bits>>63)!=0;
    const unsigned width=word?32u:64u;
    const auto sign=std::uint64_t{1}<<(width-1u), mag=bits&~binary64.sign();
    // Undefined upper word of FCTIW is model-defined sign extension; FPRF
    // is undefined for all integer conversions and handled by the caller.
    const auto finish=[word,sign](std::uint64_t result,std::uint32_t exc,bool fr,bool fi) {
        if(word){result &= UINT32_MAX;if(result&sign)result|=0xffffffff00000000ull;}
        return FpRawResult{result,exc,fr,fi};
    };
    if(mag>=binary64.infinity()){
        const auto exc=0x100u|((mag>binary64.infinity()&&!(mag&(binary64.hidden()/2)))?0x01000000u:0u);
        return finish(mag>binary64.infinity()||negative?sign:sign-1u,exc,false,false);
    }
    const int field=static_cast<int>(mag>>52), exp=field?field-1023:-1022;
    const auto sig=(mag&(binary64.hidden()-1u))|(field?binary64.hidden():0u);
    if(!sig)return finish(0,0,false,false);
    if(exp>static_cast<int>(width-1u))return finish(negative?sign:sign-1u,0x100u,false,false);
    const auto rounded=fp_round_int(sig,52-exp,toward_zero);
    if(rounded.value>(negative?sign:sign-1u))return finish(negative?sign:sign-1u,0x100u,false,false);
    return finish(negative?-rounded.value:rounded.value,rounded.inexact?0x02000000u:0u,rounded.rounded,rounded.inexact);
}
constexpr unsigned fp_result_class_raw(std::uint64_t bits,FpFormat fmt) {
    const bool neg=(bits&fmt.sign())!=0;
    const auto mag=bits&~fmt.sign();
    if(mag>fmt.infinity())return 17u;
    if(mag==fmt.infinity())return neg?9u:5u;
    if(!mag)return neg?18u:2u;
    if(mag<fmt.hidden())return neg?24u:20u;
    return neg?8u:4u;
}
// FEX and VX are derived summaries, never independently writable. Reserved bit 52 is zero.
constexpr std::uint32_t fp_status_summary(std::uint32_t fpscr) {
    fpscr &= ~0x60000800u;
    if (fpscr & 0x01f80700u) fpscr |= 0x20000000u;
    const auto flags = (fpscr >> 22) & 0xf8u; // VX/OX/UX/ZX/XX -> VE/OE/UE/ZE/XE
    if (flags & fpscr) fpscr |= 0x40000000u;
    return fpscr;
}
constexpr std::uint32_t fp_apply_result(std::uint32_t fpscr,FpRawResult r,unsigned classification) {
    if(r.exceptions&~fpscr)fpscr|=0x80000000u;
    fpscr|=r.exceptions;
    return fp_status_summary((fpscr&~0x0007f000u)|(unsigned(r.rounded)<<18)|(unsigned(r.inexact)<<17)|(classification<<12));
}
constexpr std::uint32_t vector_get(const Ppu::Vector& v, unsigned off, unsigned bytes) {
    std::uint32_t out=0;
    for (unsigned j=0;j<bytes;++j)out=(out<<8)|v[off+j];
    return out;
}
constexpr void vector_put(Ppu::Vector& v, unsigned off, unsigned bytes, std::uint32_t x) {
    for (unsigned j=bytes;j!=0;--j) {v[off+j-1]=static_cast<std::uint8_t>(x); x>>=8;}
}
constexpr std::int64_t vector_signed(std::uint32_t x, unsigned bytes) {
    const auto modulus=std::int64_t{1}<<(bytes*8u);
    return x>=modulus/2?std::int64_t{x}-modulus:std::int64_t{x};
}
template<class T> constexpr std::uint32_t comparison(T a, T b) {
    return a < b ? 8u : a > b ? 4u : 2u;  // CR field LT, GT, EQ, SO
}
constexpr std::uint32_t swap_spr_halves(std::uint32_t field) {
    return ((field & 31u) << 5) | (field >> 5);
}
// Keep fetch/decode/retire inside a budgeted loop instead of materializing
// a multiword Result and crossing the step() ABI on every instruction.
// This does not cache instruction bytes: every iteration sees current memory.
constexpr std::uint64_t rlw_mask(unsigned mb,unsigned me) {
    const auto hi=UINT64_MAX>>(32u+mb),lo=UINT64_MAX<<(31u-me);
    return mb<=me?hi&lo:hi|lo;
}
template<bool single>
Result execute(Ppu& cpu, Memory& mem, std::uint64_t budget,bool analytical_vrsqrte,bool& uncalibrated_vrsqrte,bool analytical_vrefp,bool& uncalibrated_vrefp,
               bool mfocrf_model,bool& mfocrf_undefined_used,std::optional<Ppu::MfocrfPending>& mfocrf_pending) {
    auto& pc = cpu.pc;
    auto& gpr = cpu.gpr;
    auto& fpr = cpu.fpr;
    auto& vr = cpu.vr;
    auto& vscr = cpu.vscr;
    auto& lr = cpu.lr;
    auto& ctr = cpu.ctr;
    auto& cr = cpu.cr;
    auto& xer = cpu.xer;
    auto& fpscr = cpu.fpscr;
    std::uint64_t retired = 0;
    while (retired < budget) {
        const auto cia = pc;
        if (cia & 3u) return {Stop::alignment, retired, cia, 0};
        std::uint32_t w;
        if (!mem.fetch32(cia, w)) return {Stop::memory, retired, cia, 0};
        const auto op = w >> 26;
        const auto rt = (w >> 21) & 31u;
        const auto ra = (w >> 16) & 31u;
        const auto rb = (w >> 11) & 31u;
        const auto xo = (w >> 1) & 1023u;
        const auto ui = w & 0xffffu;
        const auto si = sext(w, 16);
        const auto base = ra ? gpr[ra] : 0;
        const bool rc = (w & 1u) != 0;
        auto next = cia + 4;
        const Result unsupported{Stop::unsupported, retired, cia, w};
        if(mfocrf_pending){
            // Undefined representative is not permitted to escape through a
            // store, branch, syscall or other unproved instruction. Only
            // the immediate same-register RLWINM whose output mask selects
            // exclusively the rotated defined bits can clear this record.
            const auto& q=*mfocrf_pending;
            if(cia!=q.next_pc||op!=21||rt!=q.target||ra!=q.target)
                return {Stop::model_limit,retired,cia,w};
            const auto defined=std::rotl(q.defined_mask,static_cast<int>(rb));
            const auto dup=(std::uint64_t{defined}<<32)|defined;
            if(rlw_mask((w>>6)&31u,(w>>1)&31u)&~dup)
                return {Stop::model_limit,retired,cia,w};
        }

        const auto set_field = [&](std::uint32_t field, std::uint32_t value) {
            const auto shift = 28u - 4u * field;
            cr = (cr & ~(15u << shift)) | ((value | (xer >> 31)) << shift);
        };
        const auto record = [&](std::uint64_t value) {
            set_field(0, comparison(std::bit_cast<std::int64_t>(value), std::int64_t{0}));
        };
        const auto branch_condition = [&](std::uint32_t bo, std::uint32_t bi) {
            if (!(bo & 4u)) --ctr;
            const bool ctr_ok = (bo & 4u) || ((ctr != 0) != ((bo & 2u) != 0));
            const bool cond_ok = (bo & 16u) || (((cr >> (31u - bi)) & 1u) == ((bo >> 3) & 1u));
            return ctr_ok && cond_ok;
        };

        try {
            switch (op) {
            case 4: { // VMX logical operations use full 11-bit XO; bit zero is not Rc.
                const auto vx=w&2047u;
                const unsigned va_xo=vx&63u;
                if (va_xo==32 || va_xo==33 || va_xo==34 || (va_xo>=36 && va_xo<=41)) {
                    // ISA book I 5.9.1.4: VA-form, independent VRC in bits 21:25.
                    const auto a=vr[ra], b=vr[rb], c=vr[(vx>>6)&31u];
                    const auto clamp=[&](std::int64_t x,std::int64_t lo,std::int64_t hi) {
                        if(x<lo){vscr|=1;return lo;}
                        if(x>hi){vscr|=1;return hi;}
                        return x;
                    };
                    if(va_xo<=34) {
                        for(unsigned i=0;i<16;i+=2) {
                            const auto x=vector_get(a,i,2), y=vector_get(b,i,2), z=vector_get(c,i,2);
                            std::int64_t sum;
                            if(va_xo==34) sum=std::int64_t{x}*y+z;
                            else {
                                const auto prod=vector_signed(x,2)*vector_signed(y,2)+(va_xo==33?0x4000:0);
                                sum=clamp((prod>>15)+vector_signed(z,2),-32768,32767);
                            }
                            vector_put(vr[rt],i,2,static_cast<std::uint32_t>(sum));
                        }
                    } else {
                        const unsigned width=va_xo<=37?1u:2u;
                        const bool signed_a=va_xo==37||va_xo>=40, signed_b=va_xo>=40;
                        for(unsigned i=0;i<16;i+=4) {
                            const auto cv=vector_get(c,i,4);
                            auto sum=signed_a?vector_signed(cv,4):std::int64_t{cv};
                            for(unsigned j=i;j<i+4;j+=width) {
                                const auto av=vector_get(a,j,width), bv=vector_get(b,j,width);
                                const auto x=signed_a?vector_signed(av,width):std::int64_t{av};
                                const auto y=signed_b?vector_signed(bv,width):std::int64_t{bv};
                                sum+=x*y;
                            }
                            if(va_xo==39) sum=clamp(sum,0,UINT32_MAX);
                            if(va_xo==41) sum=clamp(sum,INT32_MIN,INT32_MAX);
                            vector_put(vr[rt],i,4,static_cast<std::uint32_t>(sum));
                        }
                    }
                } else if(vx==1034||vx==1098||(vx&1023u)==198||(vx&1023u)==454||
                          (vx&1023u)==710||(vx&1023u)==966) {
                    const bool extremum=vx==1034||vx==1098;
                    const auto kind=vx&1023u;
                    const bool nj=(vscr&0x10000u)!=0;
                    const auto a=vr[ra],b=vr[rb];
                    bool all=true,none=true;
                    for(unsigned i=0;i<16;i+=4){
                        const auto x=vmx_flush_input(vector_get(a,i,4),nj),y=vmx_flush_input(vector_get(b,i,4),nj);
                        const auto c=vmx_fp_compare(x,y);
                        std::uint32_t v;
                        if(extremum){
                            // NaN precedence VRA then VRB; no sign/payload change except quieting.
                            if(c==2)v=((x&0x7fffffffu)>0x7f800000u?x:y)|0x00400000u;
                            else if(!(x&0x7fffffffu)&&!(y&0x7fffffffu))v=vx==1034?x&y:x|y;
                            else v=(vx==1034?c>0:c<0)?x:y;
                        }else if(kind==966){ // Bounds compares x <= y and x >= -y independently.
                            const auto d=vmx_fp_compare(x,y^0x80000000u);
                            v=(c==2||c>0?0x80000000u:0u)|(d==2||d<0?0x40000000u:0u);
                            all&=v==0;
                        }else{
                            const bool pred=c!=2&&(kind==198?c==0:kind==454?c>=0:c>0);
                            v=pred?UINT32_MAX:0u;
                            all&=pred;none&=!pred;
                        }
                        vector_put(vr[rt],i,4,v);
                    }
                    if(!extremum&&(vx&1024u)){
                        const unsigned flags=kind==966?(all?0x20u:0u):all?0x80u:none?0x20u:0u;
                        cr=(cr&~0xf0u)|flags;
                    }
                } else if(va_xo==44) { // VSLDOI: concatenate A:B, select 16-byte window.
                    if(vx&1024u)return unsupported;
                    const unsigned sh=(vx>>6)&15u;
                    const auto a=vr[ra],b=vr[rb];
                    for(unsigned i=0;i<16;++i)vr[rt][i]=i+sh<16?a[i+sh]:b[i+sh-16];
                } else if(vx==12||vx==76||vx==140||vx==268||vx==332||vx==396) {
                    // VMRGH/VMRGL byte, halfword, word: interleave the selected halves.
                    const unsigned bytes=1u<<((vx>>6)&3u),offset=(vx&256u)?8u:0u;
                    const auto a=vr[ra],b=vr[rb];
                    for(unsigned i=0;i<8;i+=bytes){
                        for(unsigned j=0;j<bytes;++j){
                            vr[rt][2*i+j]=a[offset+i+j];
                            vr[rt][2*i+bytes+j]=b[offset+i+j];
                        }
                    }
                } else if(vx==1036||vx==1100||vx==452||vx==708) {
                    // Whole-vector shift (not the independent lane VSL*/VSR*).
                    const auto a=vr[ra],b=vr[rb];
                    const bool octet=vx==1036||vx==1100,right=vx==1100||vx==708;
                    const unsigned sh=octet?(b[15]>>3)&15u:b[15]&7u;
                    if(!octet)for(auto x:b)if((x&7u)!=sh)
                        return {Stop::model_limit,retired,cia,w}; // ISA undefined result, no mutation.
                    for(unsigned i=0;i<16;++i){
                        std::uint32_t v;
                        if(octet)v=right?(i>=sh?a[i-sh]:0u):(i+sh<16?a[i+sh]:0u);
                        else if(!sh)v=a[i];
                        else if(right)v=(a[i]>>sh)|(i?std::uint32_t{a[i-1]}<<(8-sh):0u);
                        else v=(std::uint32_t{a[i]}<<sh)|(i<15?a[i+1]>>(8-sh):0u);
                        vr[rt][i]=static_cast<std::uint8_t>(v);
                    }
                } else if(va_xo==46||va_xo==47||vx==10||vx==74) {
                    const bool multiply=va_xo==46||va_xo==47;
                    const auto a=vr[ra],b=vr[rb],c=vr[(vx>>6)&31u];
                    const bool nj=(vscr&0x10000u)!=0;
                    for(unsigned i=0;i<16;i+=4){
                        const auto x=vmx_fp_arith(vector_get(a,i,4),vector_get(b,i,4),
                            vector_get(c,i,4),multiply?va_xo:vx,nj);
                        vector_put(vr[rt],i,4,x);
                    }
                } else if(va_xo==42||va_xo==43) { // VSEL / VPERM, VA-form.
                    const auto a=vr[ra],b=vr[rb],c=vr[(vx>>6)&31u];
                    for(unsigned i=0;i<16;++i){
                        if(va_xo==42)vr[rt][i]=static_cast<std::uint8_t>((a[i]&~c[i])|(b[i]&c[i]));
                        else {const auto k=c[i]&31u;vr[rt][i]=k<16?a[k]:b[k-16];}
                    }
                } else if(vx==524||vx==588||vx==652||vx==780||vx==844||vx==908) {
                    // Splat an element or signed five-bit immediate into every destination lane.
                    const unsigned bytes=1u<<((vx>>6)&3u);
                    const bool immediate=(vx&256u)!=0;
                    if(immediate?rb!=0:ra>=16u/bytes)return unsupported;
                    const auto x=immediate?static_cast<std::uint32_t>(sext(ra,5)):vector_get(vr[rb],ra*bytes,bytes);
                    for(unsigned i=0;i<16;i+=bytes)vector_put(vr[rt],i,bytes,x);
                } else if((vx&63u)==14u&&vx<512u) {
                    // Pack halfwords into bytes or words into halfwords, modulo or saturating.
                    const unsigned bytes=(vx&64u)?2u:1u, mode=vx>>7;
                    const auto a=vr[ra],b=vr[rb];
                    const std::int64_t maxu=(std::int64_t{1}<<(bytes*8u))-1;
                    const std::int64_t lo=mode==3?-(maxu+1)/2:0, hi=mode==3?maxu/2:maxu;
                    for(unsigned i=0;i<16;i+=bytes){
                        const auto x=vector_get(i<8?a:b,(i&7u)*2u,bytes*2u);
                        auto z=mode>=2?vector_signed(x,bytes*2u):std::int64_t{x};
                        if(mode){
                            if(z<lo){z=lo;vscr|=1;}
                            if(z>hi){z=hi;vscr|=1;}
                        }
                        vector_put(vr[rt],i,bytes,static_cast<std::uint32_t>(z));
                    }
                } else if(vx==266||vx==330||vx==394||vx==458) {
                    if(ra)return unsupported;
                    // Transactional: strict special cases remain exact. The opt-in
                    // normal-positive analytical estimate taints only a committed vector.
                    Ppu::Vector out{};bool used_analytical=false;
                    for(unsigned i=0;i<16;i+=4){
                        const auto x=vmx_flush_input(vector_get(vr[rb],i,4),(vscr&0x10000u)!=0);
                        std::uint32_t result;
                        if(!vmx_estimate_exact(x,vx,result)){
                            const auto estimate=(vx==330&&analytical_vrsqrte)?vmx_analytical_vrsqrte(x):
                                (vx==266&&analytical_vrefp)?vmx_analytical_vrefp(x):std::nullopt;
                            if(!estimate)return {Stop::model_limit,retired,cia,w};
                            result=*estimate;used_analytical=true;
                        }
                        vector_put(out,i,4,result);
                    }
                    vr[rt]=out;
                    if(used_analytical){if(vx==330)uncalibrated_vrsqrte=true;else if(vx==266)uncalibrated_vrefp=true;}
                } else if(vx==522||vx==586||vx==650||vx==714||vx==778||vx==842||vx==906||vx==970) {
                    const bool round=vx<=714;
                    if(round&&ra)return unsupported;
                    const auto b=vr[rb];
                    bool sat=false;
                    for(unsigned i=0;i<16;i+=4) {
                        auto x=vector_get(b,i,4);
                        std::uint32_t result;
                        if(vx==778||vx==842) {
                            const bool neg=vx==842&&(x>>31);
                            result=static_cast<std::uint32_t>(fp_round_format(neg?std::uint64_t{0u-x}:x,
                                          -static_cast<int>(ra),neg,binary32).bits);
                        }else{
                            x=vmx_flush_input(x,(vscr&0x10000u)!=0);
                            result=round?vmx_round_integral(x,vx):vmx_to_fixed(x,ra,vx==970,sat);
                        }
                        vector_put(vr[rt],i,4,result);
                    }
                    if(sat)vscr|=1;
                } else if (vx==1028 || vx==1092 || vx==1156 || vx==1220 || vx==1284) {
                    const auto a=vr[ra], b=vr[rb];
                    for (unsigned i=0;i<16;++i) {
                        const unsigned x=a[i],y=b[i];
                        vr[rt][i]=static_cast<std::uint8_t>(vx==1028?x&y:vx==1092?x&~y:vx==1156?x|y:vx==1220?x^y:~(x|y));
                    }
                } else if (vx<1024 && (vx&63u)==8u && (vx&192u)<=64u) {
                    // Odd/even signed/unsigned byte and halfword multiply, full widened product.
                    const unsigned bytes=1u<<((vx>>6)&1u), stride=bytes*2u;
                    const unsigned select=(vx&512u)?0u:bytes;
                    const auto a=vr[ra], b=vr[rb];
                    for (unsigned i=0;i<16;i+=stride) {
                        const auto x=vector_get(a,i+select,bytes), y=vector_get(b,i+select,bytes);
                        const auto lhs=(vx&256u)?vector_signed(x,bytes):std::int64_t{x};
                        const auto rhs=(vx&256u)?vector_signed(y,bytes):std::int64_t{y};
                        vector_put(vr[rt],i,stride,static_cast<std::uint32_t>(lhs*rhs));
                    }
                } else if (vx==1928 || vx==1672 || vx==1544 || vx==1800 || vx==1608) {
                    // Saturating sums across all, half, or quarter of a vector (SAT is sticky).
                    const unsigned group=vx==1928?16u:vx==1672?8u:4u;
                    const unsigned width=vx==1928||vx==1672?4u:vx==1608?2u:1u;
                    const bool unsigned_sum=vx==1544;
                    const auto a=vr[ra], b=vr[rb];
                    vr[rt]={};
                    for (unsigned i=0;i<16;i+=group) {
                        const auto dst=i+group-4u;
                        const auto bv=vector_get(b,dst,4);
                        auto sum=unsigned_sum?std::int64_t{bv}:vector_signed(bv,4);
                        for(unsigned j=i;j<i+group;j+=width) {
                            const auto x=vector_get(a,j,width);
                            sum+=unsigned_sum?std::int64_t{x}:vector_signed(x,width);
                        }
                        const std::int64_t lo=unsigned_sum?0:INT32_MIN, hi=unsigned_sum?std::int64_t{UINT32_MAX}:INT32_MAX;
                        if(sum<lo){sum=lo;vscr|=1;}
                        else if(sum>hi){sum=hi;vscr|=1;}
                        vector_put(vr[rt],dst,4,static_cast<std::uint32_t>(sum));
                    }
                } else if (vx<1536 && (vx&63u)==2u && (vx&192u)<=128u) {
                    // Per-lane extrema and rounded averages; signed average rounds toward +infinity.
                    const unsigned bytes=1u<<((vx>>6)&3u);
                    const auto a=vr[ra], b=vr[rb];
                    for (unsigned i=0;i<16;i+=bytes) {
                        const auto x=vector_get(a,i,bytes), y=vector_get(b,i,bytes);
                        const auto lhs=(vx&256u)?vector_signed(x,bytes):std::int64_t{x};
                        const auto rhs=(vx&256u)?vector_signed(y,bytes):std::int64_t{y};
                        const auto z=(vx&1024u)?(lhs+rhs+1)>>1:(vx&512u)?(lhs<rhs?lhs:rhs):(lhs>rhs?lhs:rhs);
                        vector_put(vr[rt],i,bytes,static_cast<std::uint32_t>(z));
                    }
                } else if ((vx&63u)==6u && (vx&192u)<=128u && (vx&768u)!=256u) {
                    // Integer lane comparison; VC Rc is bit 10 of the low 11 bits, not bit 0.
                    const unsigned bytes=1u<<((vx>>6)&3u);
                    const auto a=vr[ra], b=vr[rb];
                    bool all=true, none=true;
                    for(unsigned i=0;i<16;i+=bytes) {
                        const auto x=vector_get(a,i,bytes), y=vector_get(b,i,bytes);
                        const bool pred=!(vx&512u)?x==y:(vx&256u)?vector_signed(x,bytes)>vector_signed(y,bytes):x>y;
                        vector_put(vr[rt],i,bytes,pred?UINT32_MAX:0u);
                        all &= pred; none &= !pred;
                    }
                    if (vx&1024u) cr=(cr&~0xf0u)|(all?0x80u:none?0x20u:0u);
                } else if (vx<1024 && (vx&63u)==4u && (vx&192u)<=128u) {
                    // Per-lane rotate/shift: count masked to log2(lane width) bits.
                    const unsigned bytes=1u<<((vx>>6)&3u), bits=bytes*8u;
                    const auto a=vr[ra], b=vr[rb];
                    for(unsigned i=0;i<16;i+=bytes) {
                        const auto x=vector_get(a,i,bytes), y=vector_get(b,i,bytes)&(bits-1u);
                        const auto z=(vx&768u)==0?static_cast<std::uint32_t>((std::uint64_t{x}<<y)|(std::uint64_t{x}>>(bits-y))):
                            (vx&768u)==256?x<<y:(vx&768u)==512?x>>y:static_cast<std::uint32_t>(vector_signed(x,bytes)>>y);
                        vector_put(vr[rt],i,bytes,z);
                    }
                } else if (vx==1540) { // MFVSCR
                    if (ra||rb) return unsupported;
                    vr[rt]={}; vector_put(vr[rt],12,4,vscr);
                } else if (vx==1604) { // MTVSCR
                    if (rt||ra) return unsupported;
                    vscr=vector_get(vr[rb],12,4)&0x00010001u;
                } else if (vx==384 || vx==1408 || (vx%64u==0 && (vx&0xffu)<=128u && (vx&768u)!=256u)) {
                    const unsigned kind=vx&768u;
                    const bool sub=(vx&1024u)!=0, carry=vx==384 || vx==1408;
                    const unsigned bytes=carry?4u:1u<<((vx>>6)&3u);
                    // Each lane uses exact integer arithmetic with a separate carry or saturation.
                    const std::int64_t modulus=std::int64_t{1}<<(bytes*8u), half=modulus/2;
                    const auto a=vr[ra], b=vr[rb];
                    for (unsigned i=0;i<16;i+=bytes) {
                        const auto x=vector_get(a,i,bytes), y=vector_get(b,i,bytes);
                        std::int64_t lhs=x, rhs=y;
                        if (kind==768u) {if(lhs>=half)lhs-=modulus;if(rhs>=half)rhs-=modulus;}
                        auto r=sub?lhs-rhs:lhs+rhs;
                        if (carry) r=sub?x>=y:r>=modulus;
                        else if (kind==512u || kind==768u) {
                            const auto min=kind==768u?-half:0, max=kind==768u?half-1:modulus-1;
                            if (r<min) {r=min;vscr|=1;}
                            else if (r>max) {r=max;vscr|=1;}
                        }
                        vector_put(vr[rt],i,bytes,static_cast<std::uint32_t>(r));
                    }
                } else return unsupported;
                break;
            }
            case 7: gpr[rt] = gpr[ra] * si; break; // mulli
            case 8: { // subfic RT,RA,SI: CA means no unsigned borrow (in 64-bit mode).
                const auto a = gpr[ra];
                gpr[rt] = si - a;
                xer = (xer & ~(1u<<29)) | (si >= a ? 1u<<29 : 0u);
                break;
            }
            case 10: case 11: { // cmpli / cmpi
                if (w & (1u << 22)) return unsupported;
                const auto v = gpr[ra];
                const bool wide = (w & (1u << 21)) != 0;
                const auto value = op == 10
                    ? (wide ? comparison(v, std::uint64_t{ui}) : comparison(static_cast<std::uint32_t>(v), ui))
                    : (wide ? comparison(std::bit_cast<std::int64_t>(v), std::bit_cast<std::int64_t>(si))
                            : comparison(std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(v)),
                                         std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(si))));
                set_field(w >> 23 & 7u, value);
                break;
            }
            case 12: case 13: { // addic / addic.
                const auto a = gpr[ra];
                const auto sum = a + si;
                xer = (xer & ~(1u << 29)) | (sum < a ? 1u << 29 : 0u);
                gpr[rt] = sum;
                if (op == 13) record(sum);
                break;
            }
            case 14: gpr[rt] = base + si; break; // addi
            case 15: gpr[rt] = base + (si << 16); break; // addis
            case 16: // bc
                if (branch_condition(rt, ra)) next = (w & 2u ? 0 : cia) + sext(w & 0xfffcu, 16);
                if (rc) lr = cia + 4;
                break;
            case 17:
                if (w != 0x44000002u) return unsupported;
                pc = next;
                return {Stop::syscall, retired + 1, cia, w};
            case 18: // b
                next = (w & 2u ? 0 : cia) + sext(w & 0x03fffffcu, 26);
                if (rc) lr = cia + 4;
                break;
            case 19: { // mcrf / cror / bclr / bcctr
                if(xo==449u){ // CROR BT,BA,BB; XL-form, bit31 reserved.
                    if(rc)return unsupported;
                    const auto a=(cr>>(31u-ra))&1u,b=(cr>>(31u-rb))&1u;
                    const auto mask=std::uint32_t{1}<<(31u-rt);
                    cr=(cr&~mask)|((a|b)<<(31u-rt));
                    break;
                }
                if(xo==0u){ // MCRF BF,BFA: exact CR nibble copy, no XER.SO injection.
                    if(w&0x0063f801u)return unsupported;
                    const auto src=28u-4u*((w>>18)&7u),dst=28u-4u*((w>>23)&7u);
                    const auto field=(cr>>src)&15u;
                    cr=(cr&~(15u<<dst))|(field<<dst);
                    break;
                }
                if ((xo != 16u && xo != 528u) || (w & 0x0000e000u)) return unsupported;
                if (xo == 528u && !(rt & 4u)) return unsupported;
                const auto target = (xo == 16u ? lr : ctr) & ~std::uint64_t{3};
                if (branch_condition(rt, ra)) next = target;
                if (rc) lr = cia + 4;
                break;
            }
            case 20: case 21: case 23: { // rlwimi / rlwinm / rlwnm: replicated ROTL32, circular 64-bit MASK.
                const auto mb=(w>>6)&31u, me=(w>>1)&31u;
                const auto sh = op == 23 ? static_cast<unsigned>(gpr[rb] & 31u) : rb;
                const auto r=std::rotl(static_cast<std::uint32_t>(gpr[rt]),static_cast<int>(sh));
                const auto dup=(std::uint64_t{r}<<32)|r;
                const auto mask=rlw_mask(mb,me);
                const auto insert = dup & mask;
                gpr[ra] = op == 20 ? (gpr[ra] & ~mask) | insert : insert;
                if(rc) record(gpr[ra]);
                if(mfocrf_pending)mfocrf_pending.reset(); // preflight proved complete result
                break;
            }
            case 24: gpr[ra] = gpr[rt] | ui; break;
            case 25: gpr[ra] = gpr[rt] | (std::uint64_t{ui} << 16); break;
            case 26: gpr[ra] = gpr[rt] ^ ui; break;
            case 27: gpr[ra] = gpr[rt] ^ (std::uint64_t{ui} << 16); break;
            case 28: gpr[ra] = gpr[rt] & ui; record(gpr[ra]); break;
            case 29: gpr[ra] = gpr[rt] & (std::uint64_t{ui} << 16); record(gpr[ra]); break;
            case 30: { // MD forms: rldicl (0), rldicr (1), rldic (2), rldimi (3)
                const auto kind=(w>>2)&7u;
                if (kind > 3) { // MDS forms: rldcl (8), rldcr (9), all other XO reserved.
                    const unsigned mds = (w >> 1) & 15u;
                    if (mds != 8 && mds != 9) return unsupported;
                    const unsigned edge = ((w >> 6) & 31u) | (w & 32u);
                    const auto mask = mds == 8 ? UINT64_MAX >> edge : UINT64_MAX << (63u - edge);
                    const auto sh = static_cast<int>(gpr[rb] & 63u);
                    gpr[ra] = std::rotl(gpr[rt], sh) & mask;
                    if (rc) record(gpr[ra]);
                    break;
                }
                const unsigned sh = rb | ((w & 2u) << 4);
                const unsigned mb = ((w >> 6) & 31u) | (w & 32u);
                constexpr auto ones = ~std::uint64_t{0};
                const auto from_mb = ones >> mb, through_me = ones << sh;
                // rldicl clears only bits left of MB (IBM numbering). The rotate
                // wraps; unlike rldic, this mask always ends at bit 63.
                const auto mask = kind==0 ? from_mb : kind==1 ? (ones << (63u - mb)) :
                                  ((mb <= 63u - sh) ? (from_mb & through_me) : (from_mb | through_me));
                const auto insert = std::rotl(gpr[rt], static_cast<int>(sh)) & mask;
                gpr[ra] = kind == 3 ? (gpr[ra] & ~mask) | insert : insert;
                if (rc) record(gpr[ra]);
                break;
            }
            case 31: {
                // Canonical heavyweight sync only; this PPU executes memory operations in order.
                if (w == 0x7c0004acu) break;
                if (xo == 278u) { // dcbt TH=0: user prefetch hint, no cache/TLB in this model.
                    if (rt != 0 || rc) return unsupported;
                    break; // No guest load, protection fault or architectural register write.
                }
                if (xo == 144u) { // Classic mtcrf (L=0) or single-field mtocrf (L=1).
                    const auto fxm = (w >> 12) & 255u;
                    if ((w & (1u<<11)) || rc) return unsupported;
                    std::uint32_t mask = 0;
                    if (w & (1u<<20)) {
                        if (!std::has_single_bit(fxm)) return unsupported;
                        mask = 15u << (4 * std::countr_zero(fxm));
                    } else {
                        for (unsigned i=0;i<8;++i)
                            if (fxm & (1u<<i)) mask |= 15u << (4*i);
                    }
                    cr = (cr & ~mask) | (static_cast<std::uint32_t>(gpr[rt]) & mask);
                    break;
                }
                if (xo == 19u) { // MFCR or explicit bounded MFOCRF defined-mask model.
                    if(w&(1u<<20)){
                        const auto fxm=(w>>12)&255u;
                        if((w&(1u<<11))||rc||!std::has_single_bit(fxm))return unsupported;
                        if(!mfocrf_model)return unsupported;
                        const auto mask=15u<<(4*std::countr_zero(fxm));
                        // Power ISA v2.04 defines only this low32 nibble. Zero
                        // elsewhere is a model representative, not physical.
                        gpr[rt]=cr&mask;
                        mfocrf_pending=Ppu::MfocrfPending{next,rt,mask};
                        mfocrf_undefined_used=true;
                    }else{
                        if (ra != 0 || rb != 0 || rc) return unsupported;
                        gpr[rt] = cr; // Classic MFCR, zero-extend all eight CR fields.
                    }
                    break;
                }
                if (xo==0u || xo==32u) { // cmp or cmpl: BF, reserved bit, L, RA, RB (Rc reserved).
                    if(rc || (w&(1u<<22))) return unsupported;
                    const bool wide=(w&(1u<<21))!=0;
                    const auto a=gpr[ra], b=gpr[rb];
                    const auto aw=static_cast<std::uint32_t>(a), bw=static_cast<std::uint32_t>(b);
                    const auto value=xo==32u ? (wide?comparison(a,b):comparison(aw,bw)) :
                        (wide?comparison(std::bit_cast<std::int64_t>(a),std::bit_cast<std::int64_t>(b)):
                              comparison(std::bit_cast<std::int32_t>(aw),std::bit_cast<std::int32_t>(bw)));
                    set_field((w>>23)&7u,value);
                    break;
                }
                if(xo==6||xo==38) { // LVSL/LVSR calculate a shuffle-control vector, not a memory load.
                    if(rc)return unsupported;
                    const auto sh=static_cast<unsigned>((base+gpr[rb])&15u);
                    const unsigned first=xo==6?sh:16u-sh;
                    for(unsigned i=0;i<16;++i)vr[rt][i]=static_cast<std::uint8_t>(first+i);
                    break;
                }
                if (xo==7 || xo==39 || xo==71 || xo==135 || xo==167 || xo==199) { // vector element load/store
                    if (rc) return unsupported;
                    const unsigned bytes=1u<<((xo>>5)&3u);
                    const auto ea=(base+gpr[rb])&~std::uint64_t{bytes-1};
                    const auto index=static_cast<unsigned>(ea&15u);
                    if (xo<128) {
                        const auto x=static_cast<std::uint32_t>(mem.read(ea,bytes));
                        vr[rt]={}; // remaining bytes architecturally undefined: choose zero.
                        vector_put(vr[rt],index,bytes,x);
                    } else mem.write(ea,bytes,vector_get(vr[rt],index,bytes));
                    break;
                }
                // Cell-specific partial-quadword left/right vector memory operations.
                // IBM Vector/SIMD PEM 2.07c tables 4-15/4-17: the Last forms
                // differ only by a cache hint (no cache model here).
                if (xo==519 || xo==551 || xo==775 || xo==807 ||
                    xo==647 || xo==679 || xo==903 || xo==935) {
                    if (rc) return unsupported;
                    const bool store=(xo&128u)!=0, right=(xo&32u)!=0;
                    const auto ea=base+gpr[rb];
                    const auto offset=static_cast<unsigned>(ea&15u);
                    const auto address=right?ea-offset:ea;
                    const unsigned count=right?offset:16u-offset;
                    const unsigned first=right?16u-offset:0u;
                    // A right operation at an aligned EA has no storage
                    // operand bytes. Otherwise require the entire backed
                    // span, not the untouched half or extra cache-line bytes.
                    if(count && !mem.covers(address,count))return {Stop::memory,retired,cia,w};
                    if(store) {
                        if(count)mem.copy(address,std::span<const std::uint8_t>(vr[rt]).subspan(first,count));
                    } else {
                        Ppu::Vector data{};
                        for(unsigned i=0;i<count;++i)data[first+i]=static_cast<std::uint8_t>(mem.read(address+i,1));
                        vr[rt]=data;
                    }
                    break;
                }
                if (xo==103 || xo==359 || xo==231 || xo==487) { // LVX/LVXL/STVX/STVXL
                    if (rc) return unsupported;
                    const auto ea = (base + gpr[rb]) & ~std::uint64_t{15};
                    if (!mem.covers(ea,16)) return {Stop::memory, retired, cia, w};
                    if (xo==103 || xo==359) {
                        auto data=vr[rt];
                        for (unsigned i=0;i<16;++i)data[i]=static_cast<std::uint8_t>(mem.read(ea+i,1));
                        vr[rt]=data;
                    } else mem.copy(ea,vr[rt]);
                    break;
                }
                if (xo == 535 || xo == 567 || xo == 599 || xo == 631 ||
                    xo == 663 || xo == 695 || xo == 727 || xo == 759 || xo == 983) {
                    const bool update = xo == 567 || xo == 631 || xo == 695 || xo == 759;
                    if (rc || (update && ra == 0)) return unsupported;
                    const auto ea = base + gpr[rb];
                    if (xo == 535 || xo == 567) fpr[rt] = fp_load_single(static_cast<std::uint32_t>(mem.read(ea, 4)));
                    else if (xo == 599 || xo == 631) fpr[rt] = mem.read(ea, 8);
                    else if (xo == 663 || xo == 695) {
                        const auto bits = fp_store_single(fpr[rt]);
                        if (!bits) return {Stop::model_limit, retired, cia, w};
                        mem.write(ea, 4, *bits);
                    } else mem.write(ea, xo == 983 ? 4u : 8u, fpr[rt]);
                    if (update) gpr[ra] = ea;
                    break;
                }
                if (xo == 21u || xo == 23u || xo == 87u || xo == 149u || xo == 151u || xo == 341u || xo == 343u) { // ldx, lwzx, lbzx, stdx, stwx, lwax, lhax (no update); Rc reserved
                    if (rc) return unsupported;
                    const auto ea = base + gpr[rb];
                    if (xo == 149u || xo == 151u) mem.write(ea, xo == 151u ? 4u : 8u, gpr[rt]);
                    else if (xo == 341u) gpr[rt] = sext(static_cast<std::uint32_t>(mem.read(ea,4)),32);
                    else if (xo == 343u) gpr[rt] = sext(static_cast<std::uint32_t>(mem.read(ea,2)),16);
                    else gpr[rt] = mem.read(ea, xo == 87u ? 1u : xo == 23u ? 4u : 8u);
                    break;
                }
                const auto spr = swap_spr_halves((w >> 11) & 1023u);
                // PowerPC VEA2.02 Book II §4.1: on the 64-bit PPE,
                // TBR268 reads all 64 bits, TBR269 zero-extends the upper word.
                // MFSPR read alias is an explicit accepted reference encoding;
                // no privileged write, unrelated TBR, or implicit clock.
                if(xo==371 || (xo==339 && (spr==268 || spr==269))){
                    if(rc || !cpu.timebase_reference() || (spr!=268 && spr!=269))return unsupported;
                    const auto tick=cpu.timebase_reference()->tick();
                    gpr[rt]=spr==268?tick:tick>>32;
                    break;
                }
                if (xo == 339 || xo == 467) { // mfspr / mtspr
                    if (rc) return unsupported;
                    if (spr == 1) {
                        if (xo == 339) gpr[rt] = xer;
                        else xer = static_cast<std::uint32_t>(gpr[rt]) & 0xe000007fu;
                    } else if (spr == 8 || spr == 9) {
                        auto& reg = spr == 8 ? lr : ctr;
                        if (xo == 339) gpr[rt] = reg;
                        else reg = gpr[rt];
                    } else return unsupported;
                    break;
                }
                std::uint64_t out;
                auto dest = ra;
                switch (xo) {
                case 104: case 616: { // neg[.] / nego[.] RT, RA; RB is reserved.
                    if (rb != 0) return unsupported;
                    const auto a = gpr[ra];
                    dest = rt; out = std::uint64_t{0} - a;
                    if (xo == 616)
                        xer = (xer & ~(1u<<30)) | (a == (std::uint64_t{1}<<63) ? 0xc0000000u : 0u);
                    break;
                }
                case 28: out = gpr[rt] & gpr[rb]; break;
                case 60: out = gpr[rt] & ~gpr[rb]; break; // andc
                case 954: case 922: case 986: // extsb[.] / extsh[.] / extsw[.]: sign-extend into the entire GPR.
                    if (rb != 0) return unsupported; // reserved X-form field
                    out = sext(static_cast<std::uint32_t>(gpr[rt]), xo == 954 ? 8 : xo == 922 ? 16 : 32);
                    break;
                case 24: case 536: { // slw[.] / srw[.] RA,RS,RB
                    const auto n = gpr[rb] & 63u;
                    const auto x = static_cast<std::uint32_t>(gpr[rt]);
                    out = n >= 32 ? 0u : (xo == 24 ? std::uint32_t(x << n) : x >> n);
                    break;
                }
                case 27: case 539: { // sld[.] / srd[.]: count is seven bits, not six
                    const auto n = gpr[rb] & 127u;
                    out = n >= 64 ? 0 : (xo == 27 ? gpr[rt] << n : gpr[rt] >> n);
                    break;
                }
                case 233: case 745: { // mulld / mulldo
                    const auto a = gpr[ra], b = gpr[rb];
                    out = a * b; // low doubleword, defined modulo 2^64
                    dest = rt;
                    if (xo == 745) {
                        constexpr auto sign = std::uint64_t{1} << 63;
                        const auto ma = (a & sign) ? -a : a, mb = (b & sign) ? -b : b;
                        const auto limit = ((a ^ b) & sign) ? sign : sign - 1;
                        const bool overflow = ma != 0 && mb > limit / ma;
                        // OV is replaced; SO is sticky. Record the updated SO below.
                        xer = (xer & ~(1u << 30)) | (overflow ? 0xc0000000u : 0u);
                    }
                    break;
                }
                case 9: case 73: { // mulhdu[.] / mulhd[.]
                    const auto a = gpr[ra], b = gpr[rb];
                    out = mul_high(a, b);
                    // Signed high half: subtract each opposite operand if its partner is negative.
                    if (xo == 73) {
                        if (a >> 63) out -= b;
                        if (b >> 63) out -= a;
                    }
                    dest = rt;
                    break;
                }
                case 11: case 75: { // mulhwu[.] / mulhw[.]
                    const auto a = static_cast<std::uint32_t>(gpr[ra]);
                    const auto b = static_cast<std::uint32_t>(gpr[rb]);
                    const auto product = xo == 11 ? std::uint64_t{a} * b : sext(a, 32) * sext(b, 32);
                    const auto high = static_cast<std::uint32_t>(product >> 32);
                    out = xo == 11 ? high : sext(high, 32);
                    dest = rt;
                    break;
                }
                case 235: { // mullw[.] RT,RA,RB (OE=0); full signed 32x32 -> 64.
                    const auto a=sext(static_cast<std::uint32_t>(gpr[ra]),32);
                    const auto b=sext(static_cast<std::uint32_t>(gpr[rb]),32);
                    dest=rt; out=a*b; // unsigned representation, no host signed-overflow UB
                    break;
                }
                case 489: case 1001: { // divd[.] / divdo[.], signed quotient toward zero
                    const auto a = std::bit_cast<std::int64_t>(gpr[ra]);
                    const auto b = std::bit_cast<std::int64_t>(gpr[rb]);
                    const bool overflow = b == 0 || (a == INT64_MIN && b == -1);
                    // RT is architecturally undefined on overflow. Choose zero, as for divdu.
                    dest = rt;
                    out = overflow ? 0 : static_cast<std::uint64_t>(a / b);
                    if (xo == 1001)
                        xer = (xer & ~(1u << 30)) | (overflow ? 0xc0000000u : 0u);
                    break;
                }
                case 457: case 969: { // divdu[.] or divduo[.], full unsigned 64-bit operands
                    const auto a=gpr[ra], b=gpr[rb];
                    dest=rt;
                    // The ISA leaves RT (and recorded LT/GT/EQ) undefined for divisor zero.
                    // Choose zero deterministically, without evaluating a host division by zero.
                    out=b ? a/b : 0;
                    if (xo==969) xer=(xer & ~(1u<<30)) | (b ? 0u : 0xc0000000u);
                    break;
                }
                case 459: case 971: // divwu[.] / divwuo[.]
                case 491: case 1003: { // divw[.] / divwo[.]
                    const auto a = static_cast<std::uint32_t>(gpr[ra]);
                    const auto b = static_cast<std::uint32_t>(gpr[rb]);
                    const bool signed_word = (xo & 511u) == 491;
                    const auto sa = std::bit_cast<std::int32_t>(a), sb = std::bit_cast<std::int32_t>(b);
                    const bool overflow = b == 0 || (signed_word && sa == INT32_MIN && sb == -1);
                    dest = rt;
                    // RT on overflow and the upper word of a valid quotient are undefined.
                    // Choose the deterministic zero policy observed in pinned PS3 autotests.
                    out = overflow ? 0u : (signed_word ? static_cast<std::uint32_t>(sa / sb) : a / b);
                    if (xo & 512u)
                        xer = (xer & ~(1u<<30)) | (overflow ? 0xc0000000u : 0u);
                    break;
                }
                case 792: case 824: // sraw[.] / srawi[.]
                case 794: case 826: case 827: { // srad[.] / sradi[.] (XS-form SH[5] in bit 1)
                    const bool word = xo == 792 || xo == 824;
                    const auto v = word ? sext(static_cast<std::uint32_t>(gpr[rt]), 32) : gpr[rt];
                    const unsigned n = xo == 824 ? rb :
                        xo >= 826 ? rb | ((w & 2u) << 4) :
                        static_cast<unsigned>(gpr[rb] & (word ? 63u : 127u));
                    const bool negative = (v >> 63) != 0;
                    // C++20 specifies arithmetic signed right shift. Keep host counts below 64.
                    out = n >= 64 ? (negative ? UINT64_MAX : 0) :
                        static_cast<std::uint64_t>(std::bit_cast<std::int64_t>(v) >> n);
                    const auto discarded = n >= 64 ? v : v & ((std::uint64_t{1} << n) - 1);
                    xer = (xer & ~(1u<<29)) | (negative && discarded ? 1u<<29 : 0u);
                    break;
                }
                case 26: case 58: // cntlzw[.] / cntlzd[.] RA,RS; zero has 32 / 64 leading zero bits.
                    if (rb != 0) return unsupported;
                    out = static_cast<std::uint64_t>(xo == 26 ? std::countl_zero(static_cast<std::uint32_t>(gpr[rt])) : std::countl_zero(gpr[rt]));
                    break;
                case 124: out = ~(gpr[rt] | gpr[rb]); break; // nor[.]
                case 284: out = ~(gpr[rt] ^ gpr[rb]); break; // eqv[.]
                case 412: out = gpr[rt] | ~gpr[rb]; break; // orc[.]
                case 476: out = ~(gpr[rt] & gpr[rb]); break; // nand[.]
                case 316: out = gpr[rt] ^ gpr[rb]; break;
                case 444: out = gpr[rt] | gpr[rb]; break;
                case 266: case 778: // add / addo
                case 10: case 522: // addc / addco
                case 138: case 650: // adde / addeo
                case 234: case 746: // addme / addmeo
                case 202: case 714: // addze / addzeo
                case 40: case 552: // subf / subfo
                case 8: case 520: // subfc / subfco
                case 136: case 648: // subfe / subfeo
                case 232: case 744: // subfme / subfmeo
                case 200: case 712: { // subfze / subfzeo
                    const unsigned kind = xo & 511u;
                    const bool minus_one = kind == 234 || kind == 232;
                    const bool zero = kind == 202 || kind == 200;
                    if ((minus_one || zero) && rb != 0) return unsupported;
                    const bool sub = kind == 40 || kind == 8 || kind == 136 || kind == 232 || kind == 200;
                    const bool extended = kind == 138 || kind == 136 || minus_one || zero;
                    const auto a = sub ? ~gpr[ra] : gpr[ra];
                    const auto b = minus_one ? UINT64_MAX : zero ? std::uint64_t{0} : gpr[rb];
                    const std::uint64_t carry = extended ? (xer >> 29) & 1u : unsigned(sub);
                    const auto sum = a + b;
                    out = sum + carry;
                    dest = rt;
                    if (kind != 266 && kind != 40) {
                        const bool carry_out = sum < a || out < sum;
                        xer = (xer & ~(1u<<29)) | (carry_out ? 1u<<29 : 0u);
                    }
                    if (xo & 512u) {
                        const bool overflow = ((~(a ^ b) & (a ^ out)) >> 63) != 0;
                        xer = (xer & ~(1u<<30)) | (overflow ? 0xc0000000u : 0u);
                    }
                    break;
                }
                default: return unsupported;
                }
                gpr[dest] = out;
                if (rc) record(out);
                break;
            }
            case 32: case 33: case 34: case 35: case 36: case 37:
            case 38: case 39: case 40: case 41: case 42: case 43: case 44: case 45: {
                const bool update = (op & 1u) != 0;
                const bool store = (op >= 36 && op <= 39) || op >= 44;
                if (update && (ra == 0 || (!store && ra == rt))) return unsupported;
                const auto ea = base + si;
                const unsigned width = (op <= 33 || (op >= 36 && op <= 37)) ? 4
                    : ((op >= 34 && op <= 35) || (op >= 38 && op <= 39)) ? 1 : 2;
                if (store) mem.write(ea, width, gpr[rt]);
                else {
                    const auto value = mem.read(ea, width);
                    gpr[rt] = (op == 42 || op == 43) ? sext(static_cast<std::uint32_t>(value), 16) : value;
                }
                if (update) gpr[ra] = ea;
                break;
            }
            case 48: case 49: case 50: case 51:
            case 52: case 53: case 54: case 55: { // lfs/lfd/stfs/stfd + update forms
                const bool update = (op & 1u) != 0;
                if (update && ra == 0) return unsupported;
                const auto ea = base + si;
                if (op < 50) fpr[rt] = fp_load_single(static_cast<std::uint32_t>(mem.read(ea, 4)));
                else if (op < 52) fpr[rt] = mem.read(ea, 8);
                else if (op < 54) {
                    const auto bits = fp_store_single(fpr[rt]);
                    if (!bits) return {Stop::model_limit, retired, cia, w};
                    mem.write(ea, 4, *bits);
                } else mem.write(ea, 8, fpr[rt]);
                if (update) gpr[ra] = ea;
                break;
            }
            case 59: { // Binary32 arithmetic; operands must be representable in binary32.
                const auto kind=xo&31u, frc=(w>>6)&31u;
                if(kind==29u){ // FMADDS / FMADDS.; single rounding after full exact multiply-add
                    if(fpscr&0xffu)return {Stop::model_limit, retired, cia, w};
                    const auto a=fp_store_single(fpr[ra]),c=fp_store_single(fpr[frc]),b=fp_store_single(fpr[rb]);
                    if(!a||!c||!b||fp_load_single(*a)!=fpr[ra]||fp_load_single(*c)!=fpr[frc]||fp_load_single(*b)!=fpr[rb])
                        return {Stop::model_limit,retired,cia,w};
                    const auto r=fp_fused_madd(fpr[ra],fpr[frc],fpr[rb],binary32);
                    if(!r)return {Stop::model_limit,retired,cia,w};
                    fpscr=fp_apply_result(fpscr,*r,fp_result_class_raw(r->bits,binary32));
                    fpr[rt]=fp_load_single(static_cast<std::uint32_t>(r->bits));
                    if(rc)cr=(cr&0xf0ffffffu)|((fpscr>>4)&0x0f000000u);
                    break;
                }
                if ((kind!=25&&kind!=20&&kind!=21&&kind!=18&&kind!=22)||
                    (kind==25?rb!=0:frc!=0)||(kind==22&&ra!=0))return unsupported;
                if (fpscr&0xffu)return {Stop::model_limit, retired, cia, w};
                const auto lhs=kind==22?rb:ra, rhs=kind==25?frc:rb;
                const auto a=fp_store_single(fpr[lhs]), b=fp_store_single(fpr[rhs]);
                if(!a||!b||fp_load_single(*a)!=fpr[lhs]||fp_load_single(*b)!=fpr[rhs])
                    return {Stop::model_limit, retired, cia, w};
                FpRawResult r{};
                if(kind==25){const auto m=fp_muls(*a,*b);r={m.word,m.exceptions,m.rounded,m.inexact};}
                else r=kind==22?fp_sqrt(*b,binary32):kind==18?fp_div(*a,*b,binary32):fp_add(*a,*b,binary32,kind==20);
                fpscr=fp_apply_result(fpscr,r,fp_result_class_raw(r.bits,binary32));
                fpr[rt]=fp_load_single(static_cast<std::uint32_t>(r.bits));
                if(rc)cr=(cr&0xf0ffffffu)|((fpscr>>4)&0x0f000000u);
                break;
            }
            case 63: {
                if((xo&31u)==29u){ // FMADD / FMADD. (A-form, all FPR fields used)
                    if(fpscr&0xffu)return {Stop::model_limit,retired,cia,w};
                    const auto r=fp_fused_madd(fpr[ra],fpr[(w>>6)&31u],fpr[rb],binary64);
                    if(!r)return {Stop::model_limit,retired,cia,w};
                    fpscr=fp_apply_result(fpscr,*r,fp_result_class_raw(r->bits,binary64));
                    fpr[rt]=r->bits;
                    if(rc)cr=(cr&0xf0ffffffu)|((fpscr>>4)&0x0f000000u);
                    break;
                }
                if(xo==18||xo==20||xo==21||xo==22||xo==12||xo==846||xo==14||xo==15||xo==814||xo==815||(xo&31u)==25){
                    const bool div=xo==18, add=xo==20||xo==21, mul=(xo&31u)==25, single_result=xo==12;
                    const bool to_int=xo==14||xo==15||xo==814||xo==815;
                    if(mul?rb!=0:(!add&&!div&&ra!=0))return unsupported;
                    if(fpscr&0xffu)return {Stop::model_limit,retired,cia,w};
                    const auto r=xo==22?fp_sqrt(fpr[rb],binary64):div?fp_div(fpr[ra],fpr[rb],binary64):add?fp_add(fpr[ra],fpr[rb],binary64,xo==20):mul?fp_mul_double(fpr[ra],fpr[(w>>6)&31u]):single_result?fp_round_single(fpr[rb]):
                        to_int?fp_to_int(fpr[rb],xo==14||xo==15,xo==15||xo==815):fp_from_int(fpr[rb]);
                    // For floating-to-integer FPRF is undefined; choose zero.
                    fpscr=fp_apply_result(fpscr,r,to_int?0u:fp_result_class_raw(r.bits,single_result?binary32:binary64));
                    fpr[rt]=single_result?fp_load_single(static_cast<std::uint32_t>(r.bits)):r.bits;
                    if(rc)cr=(cr&0xf0ffffffu)|((fpscr>>4)&0x0f000000u);
                    break;
                }
                if (xo==0 || xo==32) { // FCMPU / FCMPO: ordered numeric comparison, NaNs unordered.
                    if (rc || (rt&3u)) return unsupported;
                    if (fpscr&0x84u) return {Stop::model_limit, retired, cia, w}; // enabled invalid exception or NI
                    constexpr std::uint64_t sign=std::uint64_t{1}<<63, infinity=0x7ff0000000000000ull;
                    const auto a=fpr[ra], b=fpr[rb], ma=a&~sign, mb=b&~sign;
                    const bool nan=ma>infinity || mb>infinity;
                    const bool snan=(ma>infinity && !(a&0x0008000000000000ull)) || (mb>infinity && !(b&0x0008000000000000ull));
                    const unsigned c=nan?1u:(a==b||(!ma&&!mb))?2u:
                        ((a^b)&sign)?((a&sign)?8u:4u):((a&sign)?(ma>mb?8u:4u):(ma<mb?8u:4u));
                    const auto exc=(snan?0x01000000u:0u)|(xo==32&&nan?0x00080000u:0u);
                    if (exc&~fpscr) fpscr|=0x80000000u;
                    fpscr=fp_status_summary((fpscr&~0x0000f000u)|(c<<12)|exc);
                    const auto shift=28u-4u*(rt>>2);
                    cr=(cr&~(15u<<shift))|(c<<shift);
                    break;
                }
                if (xo==134) { // MTFSFI
                    if ((rt&3u)||ra||(rb&1u)) return unsupported;
                    const auto shift=28u-4u*(rt>>2);
                    fpscr=fp_status_summary((fpscr&~(15u<<shift))|((rb>>1)<<shift));
                } else if (xo==711) { // MTFSF: FLM selects fields independently.
                    if (w&0x02010000u) return unsupported;
                    const auto flm=(w>>17)&255u;
                    std::uint32_t mask=0;
                    for (unsigned i=0;i<8;++i) if(flm&(1u<<i))mask|=15u<<(4u*i);
                    fpscr=fp_status_summary((fpscr&~mask)|(static_cast<std::uint32_t>(fpr[rb])&mask));
                } else if (xo==583) { // MFFS: choose a quiet-NaN marker for undefined upper word.
                    if (ra||rb) return unsupported;
                    fpr[rt]=0xfff8000000000000ull|fpscr;
                } else if (xo==70 || xo==38) { // MTFSB0 / MTFSB1, set/clear FPSCR bit.
                    if (ra||rb) return unsupported;
                    const auto mask=1u<<(31u-rt);
                    if (xo==38) {
                        if (mask&0x1ff80700u&~fpscr)fpscr|=0x80000000u;
                        fpscr|=mask;
                    } else fpscr&=~mask;
                    fpscr=fp_status_summary(fpscr);
                } else { // Noncomputational FP moves: no FPSCR effects.
                    if (ra != 0 || (xo != 72 && xo != 40 && xo != 264 && xo != 136)) return unsupported;
                    const auto bits = fpr[rb];
                    constexpr auto sign = std::uint64_t{1} << 63;
                    fpr[rt] = xo == 72 ? bits : xo == 40 ? bits ^ sign : xo == 264 ? bits & ~sign : bits | sign;
                }
                if (rc) cr = (cr & 0xf0ffffffu) | ((fpscr >> 4) & 0x0f000000u);
                break;
            }
            case 58: case 62: { // ld / ldu / lwa and std / stdu
                const auto form = w & 3u;
                if (form == 3 || (op == 62 && form == 2)) return unsupported;
                const bool update = form == 1;
                if (update && (ra == 0 || (op == 58 && ra == rt))) return unsupported;
                const auto ea = base + sext(w & 0xfffcu, 16);
                if (op == 62) mem.write(ea, 8, gpr[rt]);
                else if (form == 2) gpr[rt] = sext(static_cast<std::uint32_t>(mem.read(ea, 4)), 32);
                else gpr[rt] = mem.read(ea, 8);
                if (update) gpr[ra] = ea;
                break;
            }
            default: return unsupported;
            }
        } catch (const std::out_of_range&) {
            return {Stop::memory, retired, cia, w};
        }

        pc = next;
        ++retired;
        if constexpr (single) return {Stop::running, retired, cia, w};
    }
    return {Stop::budget, retired, pc, 0};
}
} // namespace

Result Ppu::step(Memory& mem) { return execute<true>(*this, mem, 1,analytical_vrsqrte_enabled_,uncalibrated_vrsqrte_used_,analytical_vrefp_enabled_,uncalibrated_vrefp_used_,mfocrf_model_enabled_,mfocrf_undefined_representative_used_,mfocrf_pending_); }

Result Ppu::run(Memory& mem, std::uint64_t budget) {
    return execute<false>(*this, mem, budget,analytical_vrsqrte_enabled_,uncalibrated_vrsqrte_used_,analytical_vrefp_enabled_,uncalibrated_vrefp_used_,mfocrf_model_enabled_,mfocrf_undefined_representative_used_,mfocrf_pending_);
}
} // namespace cellseed
