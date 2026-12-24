#pragma once
#include "round_math.hpp"
namespace fp_prefix {
// Compare positive dyadic products without host sqrt/division or 128-bit extension.
// A triple multiply of a 24-bit denominator and two 25-bit midpoint significands
// fits 74 bits; compare normalized exact 128-bit integers plus exponents.
struct Sig128 {U64 lo,hi;};
Sig128 triple(U64 a,U64 b,U64 c){
 const U64 p=a*b, low=(p&0xffffffffu)*c,high=(p>>32)*c,sum=low+(high<<32);
 return {sum,(high>>32)+(sum<low)};
}
unsigned width(Sig128 a){return a.hi?64u+std::bit_width(a.hi):std::bit_width(a.lo);}
Sig128 align(Sig128 a,unsigned shift){
 if(!shift)return a;
 if(shift>=64)return {0,a.lo<<(shift-64)};
 return {a.lo<<shift,(a.hi<<shift)|(a.lo>>(64-shift))};
}
int compare(Sig128 a,int ae,Sig128 b,int be){
 const unsigned aw=width(a),bw=width(b);
 if(!aw||!bw)return aw==bw?0:aw?1:-1;
 const int atop=int(aw)+ae,btop=int(bw)+be;
 if(atop!=btop)return atop>btop?1:-1;
 a=align(a,128-aw);b=align(b,128-bw);
 if(a.hi!=b.hi)return a.hi>b.hi?1:-1;
 return a.lo==b.lo?0:a.lo>b.lo?1:-1;
}
// Model: nearest-even rounding of mathematical a/sqrt(d), d positive normal.
// No RSX accuracy claim. Reject zero/negative/non-normal denominator and
// a nonzero exact result smaller than min normal, or rounded overflow.
U divsq(U a,U d,unsigned pc){
 if(!valid(a)||!valid(d)||d<0x00800000u||d>=0x7f800000u)reject(pc,"DIVSQ domain");
 if(!(a&0x7fffffffu))return a;
 const auto x=split(a),y=split(d);
 const Sig128 rhs{x.n*x.n,0};const int re=2*x.e;
 auto c=[&](U64 n,int e){return compare(triple(n,n,y.n),2*e+y.e,rhs,re);};
 auto cw=[&](U bits){auto t=split(bits);return c(t.n,t.e);};
 if(cw(0x00800000u)>0)reject(pc,"DIVSQ non-normal range");
 U lo=0x00800000u,hi=0x7f7fffffu;
 while(lo<hi){U mid=lo+(hi-lo+1)/2;if(cw(mid)<=0)lo=mid;else hi=mid-1;}
 const auto z=split(lo);const auto next=lo==0x7f7fffffu?Dy{0x800000u,105,false}:split(lo+1);
 const auto e=z.e<next.e?z.e:next.e;
 const U64 mn=(z.n<<unsigned(z.e-e))+(next.n<<unsigned(next.e-e));
 const int midpoint=c(mn,e-1);
 if(midpoint<0||(midpoint==0&&(lo&1u))){if(lo==0x7f7fffffu)reject(pc,"DIVSQ rounded overflow");++lo;}
 return (a&0x80000000u)|lo;
}
}
