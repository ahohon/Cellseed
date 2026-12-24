#include "rsxtest_diffuse_exact.hpp"
#include <bit>
namespace cellseed::rsxtest_vp_exact {
namespace {
using U64=std::uint64_t;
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
U dot(std::array<U,4> a,std::array<U,4> b,bool dph,RoundModel model,unsigned pc){
 std::array<Term,4> terms{};for(unsigned i=0;i<4;++i)terms[i]=(dph&&i==3)?scalar(b[i],pc):product(a[i],b[i],pc);
 if(model==RoundModel::fused_dot_rne)return rne(exact_sum(terms,pc),pc);
 if(model!=RoundModel::separate_rne)reject(pc,"unknown rounding model");
 U acc=rne(terms[0],pc);
 for(unsigned i=1;i<4;++i){const U x=rne(terms[i],pc);const std::array<Term,2> pair{scalar(acc,pc),scalar(x,pc)};acc=rne(exact_sum(pair,pc),pc);}
 return acc;
}
}
RoundedEvaluation Program::evaluate_rounded(const Bank& inputs,const Bank& constants,RoundModel model) const{
 if(model!=RoundModel::separate_rne&&model!=RoundModel::fused_dot_rne)reject(0,"unknown rounding model");
 Bank out{};Register temp{};
 for(unsigned pc=0;pc<instructions_.size();++pc){
  const auto& d=instructions_[pc];auto& dest=d.temp?temp:out[d.dst];auto next=dest;
  auto read=[&](const Operand& o,unsigned lane){
   const auto& r=o.file==1?temp:o.file==2?inputs[o.index]:constants[o.index];
   const auto j=o.lane[lane];if(!(r.defined&(1u<<j)))reject(pc,"undefined lane");
   const U value=r.bits[j];if(!valid(value))reject(pc,"round model numeric domain");
   return value;
  };
  if(d.op==1){for(unsigned j=0;j<4;++j)if(d.mask&(1u<<j))next.bits[j]=read(d.a,j);}
  else{
   std::array<U,4> a{},b{};
   for(unsigned j=0;j<4;++j){if(d.op!=6||j!=3)a[j]=read(d.a,j);b[j]=read(d.b,j);}
   const U value=dot(a,b,d.op==6,model,pc);
   for(unsigned j=0;j<4;++j)if(d.mask&(1u<<j))next.bits[j]=value;
  }
  next.defined|=d.mask;dest=next;
 }
 return {{temp,out},true}; // Always model-tainted; never inferred from numerical agreement.
}
}
