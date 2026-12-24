#pragma once
#include "cc_math.hpp"
namespace fp_prefix {
bool subnormal(U x){const U m=x&0x7fffffffu;return m&&m<0x00800000u;}
U rne_ieee_tiny(const Term& z,unsigned pc){
 int hi=639;while(hi>=0&&!bit(z.magnitude,unsigned(hi)))--hi;
 const U sign=z.negative?0x80000000u:0;
 if(hi<0)return sign;
 if(hi>=172)return rne(z,pc); // exponent >= -126
 // Exact grid unit2^-298; subnormal binary32 quantum2^-149.
 constexpr unsigned shift=149;
 U mant=0;for(unsigned j=0;j<23;++j)if(bit(z.magnitude,shift+j))mant|=1u<<j;
 if(bit(z.magnitude,shift-1)&&(lower_any(z.magnitude,shift-1)||(mant&1)))++mant;
 return sign|mant; // includes carry to minimum normal 0x00800000
}
U ex2_ieee_tiny(U x,unsigned pc){
 if(x==0xff800000u)return 0;
 if(!valid(x))reject(pc,"EX2 tiny input domain");
 // 2^x <= 2^-150 (half min subnormal), ties to +0; exact inequality.
 if(x>=0xc3160000u)return 0; // finite negative x <= -150
 const auto d=exp_parts(x,pc,-150);
 if(!d.frac.hi)return rne_ieee_tiny({scaled(1,d.floor,pc),false},pc);
 const auto y=exp_interval(mul_q(d.frac,ln_two(),pc),pc);
 const U a=rne_ieee_tiny({scaled(y.lo,d.floor-60,pc),false},pc),
         b=rne_ieee_tiny({scaled(y.hi,d.floor-60,pc),false},pc);
 if(a!=b)reject(pc,"EX2 tiny rounding interval ambiguous");
 return a;
}
Dy split_ieee(U x){
 if(subnormal(x))return {x&0x7fffffu,-149,(x>>31)!=0};
 return split(x);
}
U multiply_ieee_tiny(U a,U b,unsigned pc){
 if(!(valid(a)||subnormal(a))||!(valid(b)||subnormal(b)))reject(pc,"tiny multiply domain");
 const auto x=split_ieee(a),y=split_ieee(b);
 return rne_ieee_tiny({scaled(x.n*y.n,x.e+y.e,pc),x.neg!=y.neg},pc);
}
}
