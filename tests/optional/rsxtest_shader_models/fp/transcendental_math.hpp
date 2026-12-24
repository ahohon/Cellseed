#pragma once
#include "divsq_math.hpp"
namespace fp_prefix {
// Positive directed fixed-point enclosures, unit 2^-60. Products computed
// with portable exact 128-bit limb arithmetic, not host FP.
constexpr U64 one60=U64(1)<<60;
struct Interval {U64 lo,hi;};
U64 plus_checked(U64 a,U64 b,unsigned pc){if(b>UINT64_MAX-a)reject(pc,"Q60 add overflow");return a+b;}
Sig128 pair_product(U64 a,U64 b){
 const U64 a0=a&0xffffffffu,a1=a>>32,b0=b&0xffffffffu,b1=b>>32;
 const U64 p=a0*b0,q=a0*b1,r=a1*b0,s=a1*b1;
 const U64 x=p+(q<<32),y=x+(r<<32);
 return {y,s+(q>>32)+(r>>32)+(x<p)+(y<x)};
}
U64 mul_q(U64 a,U64 b,bool ceiling,unsigned pc){
 const auto p=pair_product(a,b);
 if(p.hi>UINT64_MAX>>4)reject(pc,"Q60 product overflow");
 const U64 q=(p.hi<<4)|(p.lo>>60);
 return plus_checked(q,ceiling&&bool(p.lo&(one60-1)),pc);
}
Interval mul_q(Interval a,Interval b,unsigned pc){return {mul_q(a.lo,b.lo,false,pc),mul_q(a.hi,b.hi,true,pc)};}
U64 ceil_div(U64 a,U64 b){return a/b+bool(a%b);}
Interval div_small(Interval x,U64 n){return {x.lo/n,ceil_div(x.hi,n)};}
Interval add_q(Interval a,Interval b,unsigned pc){return {plus_checked(a.lo,b.lo,pc),plus_checked(a.hi,b.hi,pc)};}
U64 ratio_q(U64 n,U64 d,bool ceiling,unsigned pc){
 if(!d||d>UINT64_MAX/2||n/d>7)reject(pc,"Q60 ratio range");
 U64 q=n/d,r=n%d;
 for(unsigned i=0;i<60;++i){q<<=1;r<<=1;if(r>=d){r-=d;q|=1;}}
 return plus_checked(q,ceiling&&r,pc);
}
// ln(m)=2*atanh(t), t=(m-1)/(m+1), 0<=t<=1/3.
// First 32 terms, remaining tail < 2^-60 before factor2, using t<=1/3.
Interval ln_atanh(U64 n,U64 d,unsigned pc){
 if(n>d/3)reject(pc,"atanh domain");
 if(!n)return {0,0};
 const Interval t{ratio_q(n,d,false,pc),ratio_q(n,d,true,pc)};
 const auto t2=mul_q(t,t,pc);
 Interval power=t,sum{};
 for(unsigned k=0;k<32;++k){sum=add_q(sum,div_small(power,2u*k+1u),pc);power=mul_q(power,t2,pc);}
 const auto upper=plus_checked(sum.hi,1,pc);
 return {plus_checked(sum.lo,sum.lo,pc),plus_checked(upper,upper,pc)};
}
Interval ln_two(){static const auto v=ln_atanh(1,3,0);return v;}
Term logvalue(int e,U64 f,unsigned pc){
 const auto part=scaled(f,-60,pc);
 if(e>=0)return {add(scaled(U64(e),0,pc),part,pc),false};
 const auto whole=scaled(U64(-e),0,pc);
 if(cmp(whole,part)<0)reject(pc,"LG2 interval crossing");
 return {sub(whole,part,pc),cmp(whole,part)!=0};
}
U same_round(Term a,Term b,unsigned pc){const U x=rne(a,pc),y=rne(b,pc);if(x!=y)reject(pc,"transcendental rounding interval ambiguous");return x;}
U lg2_math(U x,unsigned pc){
 if(!(x&0x7fffffffu))return 0xff800000u; // documented NV LG2 +/-0 -> -INF
 if(x<0x00800000u||x>=0x7f800000u)reject(pc,"LG2 domain");
 const int e=int((x>>23)&255)-127;
 const U64 m=0x800000u|(x&0x7fffffu);
 if(m==0x800000u)return rne(logvalue(e,0,pc),pc);
 const auto l=ln_atanh(m-0x800000u,m+0x800000u,pc),den=ln_two();
 const Interval f{ratio_q(l.lo,den.hi,false,pc),ratio_q(l.hi,den.lo,true,pc)};
 if(f.hi>one60)reject(pc,"LG2 fraction enclosure");
 return same_round(logvalue(e,f.lo,pc),logvalue(e,f.hi,pc),pc);
}
struct ExpParts{int floor;Interval frac;};
ExpParts exp_parts(U x,unsigned pc,int minimum=-126){
 if(!(x&0x7fffffffu))return {0,{0,0}};
 if(!valid(x)||((x>>23)&255)>134)reject(pc,"EX2 input range");
 auto d=split(x);
 if(d.e>=0)reject(pc,"EX2 range");
 const unsigned k=unsigned(-d.e);
 U64 whole=k>=64?0:d.n>>k;
 U64 rem=k>=64?d.n:d.n&((U64(1)<<k)-1);
 Interval f{};
 if(rem){
  if(k<=60){f.lo=f.hi=rem<<(60-k);}
  else {const unsigned s=k-60;f.lo=s>=64?0:rem>>s;
   const bool lost=s>=64?true:bool(rem&((U64(1)<<s)-1));f.hi=f.lo+lost;}
 }
 int integer=int(whole);
 if(d.neg){integer=-integer;if(rem){--integer;f={one60-f.hi,one60-f.lo};}}
 if(integer<minimum||integer>127)reject(pc,"EX2 finite normal range");
 return {integer,f};
}
// exp(z), 0<=z<=ln2<1: first 33 terms (k=0..32).
// Tail <2/33! < 2^-60. Directed per-operation rounding encloses all terms.
Interval exp_interval(Interval z,unsigned pc){
 if(z.hi>=one60)reject(pc,"EX2 series range");
 Interval term{one60,one60},sum=term;
 for(unsigned k=1;k<=32;++k){term=div_small(mul_q(term,z,pc),k);sum=add_q(sum,term,pc);}
 sum.hi=plus_checked(sum.hi,1,pc);return sum;
}
U ex2_math(U x,unsigned pc){
 if(x==0xff800000u)return 0; // only caller-validated LG2-zero lineage in FP evaluator
 const auto d=exp_parts(x,pc);
 if(!d.frac.hi)return rne({scaled(1,d.floor,pc),false},pc);
 const auto y=exp_interval(mul_q(d.frac,ln_two(),pc),pc);
 return same_round({scaled(y.lo,d.floor-60,pc),false},{scaled(y.hi,d.floor-60,pc),false},pc);
}
}
