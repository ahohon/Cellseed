#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
namespace fp_prefix { using U=std::uint32_t;using U64=std::uint64_t;
struct Error:std::runtime_error {unsigned slot;Error(unsigned s,const char* why):std::runtime_error(why),slot(s){}};
struct Wide {std::array<U64,10> a{};};
[[noreturn]] void reject(unsigned pc,const char* why){throw Error(pc,why);}
int cmp(const Wide& x,const Wide& y){for(unsigned i=10;i--;)if(x.a[i]!=y.a[i])return x.a[i]>y.a[i]?1:-1;return 0;}
Wide add(Wide x,const Wide& y,unsigned pc){
 U64 carry=0;for(unsigned i=0;i<10;++i){const auto a=x.a[i],s=a+y.a[i],t=s+carry;carry=(s<a)||(t<s);x.a[i]=t;}
 if(carry)reject(pc,"wide sum overflow");
 return x;
}
Wide sub(Wide x,const Wide& y,unsigned pc){
 U64 borrow=0;for(unsigned i=0;i<10;++i){const auto a=x.a[i],s=a-y.a[i],t=s-borrow;borrow=(a<y.a[i])||(s<borrow);x.a[i]=t;}
 if(borrow)reject(pc,"wide subtraction underflow");
 return x;
}
Wide scaled(U64 n,int e,unsigned pc){
 Wide x{};if(!n)return x;
 // Fixed exact grid unit2^-298, covers every product of binary32 normal values.
 const int shift=e+298;if(shift<0||shift>639||unsigned(shift)+std::bit_width(n)>640)reject(pc,"wide scale");
 const unsigned w=unsigned(shift)/64,r=unsigned(shift)%64;
 x.a[w]=n<<r;if(r&&w+1<10)x.a[w+1]=n>>(64-r);return x;
}
bool bit(const Wide& x,unsigned i){return (x.a[i/64]>>(i%64))&1u;}
bool lower_any(const Wide& x,unsigned count){
 for(unsigned i=0;i<count/64;++i)if(x.a[i])return true;
 const auto r=count%64;return r&&(x.a[count/64]&((U64(1)<<r)-1));
}
struct Term {Wide magnitude;bool negative=false;};
bool valid(U x){const U m=x&0x7fffffffu;return m==0||(m>=0x00800000u&&m<0x7f800000u);}
struct Dy {U64 n;int e;bool neg;};
Dy split(U x){return {x&0x7fffffffu?U64(0x800000u|(x&0x7fffffu)):0,int((x>>23)&255)-150,(x>>31)!=0};}
Term product(U x,U y,unsigned pc){auto a=split(x),b=split(y);return {scaled(a.n*b.n,a.e+b.e,pc),a.neg!=b.neg};}
Term scalar(U x,unsigned pc){auto a=split(x);return {scaled(a.n,a.e,pc),a.neg};}
U rne(const Term& z,unsigned pc){
 int hi=639;while(hi>=0&&!bit(z.magnitude,unsigned(hi)))--hi;
 const U sign=z.negative?0x80000000u:0;
 if(hi<0)return sign;
 int e=hi-298;
 // Explicitly refuse exact nonzero magnitude below normal before rounding.
 if(e<-126||e>127)reject(pc,"round model non-normal range");
 const unsigned shift=unsigned(hi)-23;
 U mant=0;for(unsigned j=0;j<24;++j)if(bit(z.magnitude,shift+j))mant|=1u<<j;
 if(shift&&bit(z.magnitude,shift-1)&&(lower_any(z.magnitude,shift-1)||(mant&1)))++mant;
 if(mant==0x1000000u){mant>>=1;++e;}
 if(e>127)reject(pc,"round model overflow");
 return sign|(U(e+127)<<23)|(mant&0x7fffffu);
}
Term exact_sum(std::span<const Term> terms,unsigned pc){
 Wide pos{},neg{};bool all_negative_zero=true;
 for(auto& t:terms){if(t.negative)neg=add(neg,t.magnitude,pc);else {pos=add(pos,t.magnitude,pc);all_negative_zero=false;}}
 int order=cmp(pos,neg);if(order==0){
   // RN-even exact cancellation -> +0; all negative-zero inputs retain -0.
   const Wide zero{};return {zero,all_negative_zero&&cmp(pos,zero)==0};
 }
 return order>0?Term{sub(pos,neg,pc),false}:Term{sub(neg,pos,pc),true};
}
}
