#include "rsxtest_diffuse_exact.hpp"
#include <bit>
#include <utility>
namespace cellseed::rsxtest_vp_exact {
namespace {
U be(std::span<const std::uint8_t> b,unsigned i){return (U(b[i])<<24)|(U(b[i+1])<<16)|(U(b[i+2])<<8)|b[i+3];}
[[noreturn]] void reject(unsigned pc,const char* why){throw Error(pc,why);}
Operand operand(U v,unsigned input,unsigned constant,unsigned pc){
 Operand r; r.file=v&3;const unsigned idx=(v>>2)&63;
 if(v&0x10000 || idx || !r.file)reject(pc,"source modifier or register outside bounded direct profile");
 r.index=r.file==2?input:r.file==3?constant:0;
 if(r.index>=16)reject(pc,"source index outside bounded profile");
 for(unsigned i=0;i<4;++i)r.lane[i]=(v>>(14-2*i))&3;
 return r;
}
bool normal_or_zero(U x){const U m=x&0x7fffffffu;return m==0||(m>=0x00800000u&&m<0x7f800000u);}
struct Dy {std::int64_t n;int exp;};
Dy unpack(U x){if(!(x&0x7fffffffu))return {0,0};const auto s=std::int64_t(0x800000u|(x&0x7fffffu));return {(x>>31)?-s:s,int((x>>23)&255)-150};}
U pack(Dy d,unsigned pc){
 if(!d.n)return 0;
 const bool neg=d.n<0;
 std::uint64_t n=neg?std::uint64_t(-d.n):std::uint64_t(d.n);
 const unsigned w=std::bit_width(n);const int e=d.exp+int(w)-1;
 if(e<-126||e>127)reject(pc,"numeric range");
 if(w>24){const auto shift=w-24;if(n&((std::uint64_t(1)<<shift)-1))reject(pc,"inexact arithmetic");n>>=shift;}
 else n<<=24-w;
 return (neg?0x80000000u:0)|(U(e+127)<<23)|(U(n)&0x7fffffu);
}
U multiply(U a,U b,unsigned pc){
 const auto x=unpack(a),y=unpack(b);
 return pack({x.n*y.n,x.exp+y.exp},pc);
}
U add(U a,U b,unsigned pc){
 auto x=unpack(a),y=unpack(b);
 if(!x.n)return b&0x7fffffffu?b:0;
 if(!y.n)return a&0x7fffffffu?a:0;
 if(x.exp<y.exp)std::swap(x,y);
 const unsigned d=unsigned(x.exp-y.exp);
 if(d>24)reject(pc,"inexact arithmetic");
 return pack({x.n*(std::int64_t(1)<<d)+y.n,y.exp},pc);
}
// Each product and each subset sum must be exactly finite normal (or mathematical zero).
// Consequently every possible binary association and fused accumulation gives the same
// mathematical value. Do not assign a physical signed zero to an ambiguous final result.
U dot(std::array<U,4> a,std::array<U,4> b,bool dph,unsigned pc){
 std::array<U,4> term{};bool negative_zero_term=false,nonzero=false;
 for(unsigned i=0;i<4;++i){
  if(dph&&i==3){term[i]=b[i]&0x7fffffffu?b[i]:0;negative_zero_term|=b[i]==0x80000000u;}
  else {
   const bool z=!(a[i]&0x7fffffffu)||!(b[i]&0x7fffffffu);
   negative_zero_term|=z&&((a[i]^b[i])>>31);
   term[i]=multiply(a[i],b[i],pc);
  }
  nonzero|=term[i]!=0;
 }
 std::array<U,16> sum{};
 for(unsigned mask=1;mask<16;++mask){unsigned i=std::countr_zero(mask);sum[mask]=add(sum[mask^(1u<<i)],term[i],pc);}
 if(sum[15]==0&&(nonzero||negative_zero_term))reject(pc,"ambiguous signed zero");
 return sum[15];
}
}
Program Program::decode(std::span<const std::uint8_t> code){
 if(code.empty()||code.size()%16||code.size()>192)reject(0,"bounded complete 1..12 slots");
 std::vector<Instruction> result;
 for(unsigned i=0;i<code.size();i+=16){
  const unsigned pc=i/16;U a=be(code,i),h=be(code,i+4),k=be(code,i+8),t=be(code,i+12);
  Instruction d;d.op=(h>>22)&31;
  if((h>>27)||!(d.op==1||d.op==6||d.op==7))reject(pc,"unsupported vector/scalar opcode");
  if((a&~0x401f8000u)!=0x00001c6c || (t&0x001e1f82)!=0x1f80)reject(pc,"unsupported control/indexing");
  const unsigned mask=(t>>13)&15,out=(t>>2)&31,tmp=(a>>15)&63;
  d.temp=(a&0x40000000u)==0;d.dst=d.temp?tmp:out;
  if(!mask||(!d.temp&&(out>=16||tmp!=63))||(d.temp&&(out!=31||tmp!=0)))reject(pc,"destination");
  if(bool(t&1)!=(i+16==code.size()))reject(pc,"LAST");
  for(unsigned j=0;j<4;++j)d.mask|=((mask>>(3-j))&1)<<j;
  const unsigned in=(h>>8)&15,c=(h>>12)&1023;
  const U p0=((h&255)<<9)|(k>>23),p1=(k>>6)&0x1ffff,p2=((k&63)<<11)|(t>>21);
  if(p2!=0x1b02u||(d.op==1&&p1!=0x1b02u))reject(pc,"inactive source");
  d.a=operand(p0,in,c,pc);
  if(d.op!=1)d.b=operand(p1,in,c,pc);
  // Admit the three actual operand shapes only, no arbitrary state or control.
  if(d.op==6&&(!d.temp||d.a.file!=2||d.b.file!=3))reject(pc,"DPH shape");
  if(d.op==7&&(d.temp||d.a.file!=3||d.b.file!=1))reject(pc,"DP4 shape");
  if(d.op==1&&(d.temp||(d.a.file!=2&&d.a.file!=3)))reject(pc,"MOV shape");
  if(d.a.file!=3&&d.b.file!=3&&c)reject(pc,"unused constant");
  if(d.a.file!=2&&d.b.file!=2&&in)reject(pc,"unused input");
  result.push_back(d);
 }
 return Program(std::move(result));
}
Evaluation Program::evaluate(const Bank& inputs,const Bank& constants) const{
 Bank out{};Register temp{};
 for(unsigned pc=0;pc<instructions_.size();++pc){
  const auto& d=instructions_[pc];auto& dest=d.temp?temp:out[d.dst];auto next=dest;
  auto read=[&](const Operand& o,unsigned lane){
   const auto& r=o.file==1?temp:o.file==2?inputs[o.index]:constants[o.index];
   const auto j=o.lane[lane];if(!(r.defined&(1u<<j)))reject(pc,"undefined lane");
   const U value=r.bits[j];if(!normal_or_zero(value))reject(pc,"numeric domain");
   return value;
  };
  if(d.op==1){
   for(unsigned j=0;j<4;++j)if(d.mask&(1u<<j))next.bits[j]=read(d.a,j);
  }else{
   std::array<U,4> a{},b{};
   for(unsigned j=0;j<4;++j){if(d.op!=6||j!=3)a[j]=read(d.a,j);b[j]=read(d.b,j);}
   const U value=dot(a,b,d.op==6,pc);
   for(unsigned j=0;j<4;++j)if(d.mask&(1u<<j))next.bits[j]=value;
  }
  next.defined|=d.mask;dest=next;
 }
 return {temp,out};
}
}
