#include "divsq_math.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
#include <string>
namespace fp_prefix {
struct Reg {std::array<U,4> bits{};unsigned mask=0;};
using Bank=std::array<Reg,4>;
enum class Model{strict,separate,fused};
U word(std::span<const std::uint8_t> b,unsigned i){return (U(b[i])<<8)|b[i+1]|(U(b[i+2])<<24)|(U(b[i+3])<<16);}
struct Src{unsigned type,index;bool neg;std::array<unsigned,4> sw;};
struct Inst{unsigned slot,op,dst,mask,input,count;std::array<Src,2> src{};Reg literal{};};
struct Program{std::vector<Inst> ins;unsigned next_slot;U next_word;};
Program decode(std::span<const std::uint8_t> b){
 if(b.size()!=640)reject(0,"original bounded 40-slot code");
 Program p{};
 for(unsigned at=0;at<320;at+=16){
  const unsigned slot=at/16;U w=word(b,at),a=word(b,at+4),c=word(b,at+8),d=word(b,at+12);
  Inst x{};x.slot=slot;x.op=(w>>24)&63;x.dst=(w>>1)&63;x.mask=(w>>9)&15;x.input=(w>>13)&15;
  if((w&~0x3f01fe7eu)||x.dst>=4||!x.mask||(x.op!=1&&x.op!=3&&x.op!=5&&x.op!=0x3b&&x.op!=9))reject(slot,"unsupported opcode/control");
  // FP condition TR, identity condition swizzle, full precision/no saturate/scale/abs,
  // identity inactive sources and perspective input field on MOV only in this prefix.
  if((a&0xfffc0000u)!=0x1c9c0000u||(c&0xfffc0000u)||(d!=0x0001c800u&&d!=0x3fe1c800u&&d!=0xbfe1c800u))reject(slot,"unsupported condition/control");
  x.count=x.op==1?1:2;
  for(unsigned j=0;j<x.count;++j){
   const U u=j?c:a;
   auto& o=x.src[j];o.type=u&3;o.index=(u>>2)&63;o.neg=(u>>17)&1;
   if((u&0x100u)||o.type>2||(o.type==0&&o.index>=4)||(o.type!=0&&o.index))reject(slot,"unsupported source");
   for(unsigned k=0;k<4;++k)o.sw[k]=(u>>(9+2*k))&3;
  }
  bool has_in=false,has_c=false;
  for(unsigned j=0;j<x.count;++j){has_in|=x.src[j].type==1;has_c|=x.src[j].type==2;}
  if(x.op==0x3b){
   if((x.src[0].type!=0&&x.src[0].type!=1)||x.src[1].type!=0||x.src[0].neg||x.src[1].neg)reject(slot,"DIVSQ source shape");
   for(unsigned k=1;k<4;++k)if(x.src[1].sw[k]!=x.src[1].sw[0])reject(slot,"DIVSQ scalar denominator");
  }
  if(has_in?(!((x.input==4&&d==0x3fe1c800u)||(x.input==5&&d==0xbfe1c800u))):(x.input||d!=0x0001c800u))reject(slot,"unsupported perspective/input");
  if(x.count==1&&c!=0x0001c800u)reject(slot,"inactive source");
  if(has_c){if(at+32>320)reject(slot,"literal extent");at+=16;x.literal.mask=15;for(unsigned j=0;j<4;++j)x.literal.bits[j]=word(b,at+j*4);}
  p.ins.push_back(x);
 }
 if(p.ins.size()!=16)reject(0,"unexpected prefix count");
 p.next_slot=20;p.next_word=word(b,320);if(p.next_word!=0x1d000202u)reject(20,"unexpected LG2 boundary");
 return p;
}
bool zero(U x){return !(x&0x7fffffffu);}
U add_op(U a,U b,Model mode,unsigned pc){
 const std::array<Term,2> terms{scalar(a,pc),scalar(b,pc)};const auto ideal=exact_sum(terms,pc);const U rounded=rne(ideal,pc);
 if(mode==Model::strict){
  if(cmp(scalar(rounded,pc).magnitude,ideal.magnitude)||(zero(rounded)&&(a||b)))reject(pc,"inexact or ambiguous zero");
 }
 return rounded;
}
U dot3(std::array<U,3> a,std::array<U,3> b,Model mode,unsigned pc){
 std::array<Term,3> terms{};for(unsigned i=0;i<3;++i)terms[i]=product(a[i],b[i],pc);
 if(mode==Model::fused)return rne(exact_sum(terms,pc),pc);
 if(mode==Model::strict){
  for(unsigned m=1;m<8;++m){std::array<Term,3> sel{};unsigned k=0;for(unsigned j=0;j<3;++j)if(m>>j&1)sel[k++]=terms[j];
   auto t=exact_sum(std::span(sel).first(k),pc);const auto z=rne(t,pc);
   if(cmp(scalar(z,pc).magnitude,t.magnitude))reject(pc,"inexact dot subset");
  }
  const auto t=exact_sum(terms,pc);const auto z=rne(t,pc);
  if(zero(z)){for(auto& x:terms)if(x.negative||cmp(x.magnitude,Wide{}))reject(pc,"ambiguous dot zero");}
  return z;
 }
 U sum=rne(terms[0],pc);for(unsigned j=1;j<3;++j)sum=add_op(sum,rne(terms[j],pc),mode,pc);
 return sum;
}
U maximum(U a,U b,Model mode,unsigned pc){
 if(zero(a)&&zero(b)){if(a!=b&&mode==Model::strict)reject(pc,"mixed zero MAX");return a&b;}
 auto key=[](U x){return x>>31?~x:x^0x80000000u;};return key(a)<key(b)?b:a;
}
struct Result{Bank bank{};const bool uncalibrated;unsigned boundary;};
Result evaluate(const Program& p,const Reg& endpoint,const Reg& normal,Model mode,unsigned count,bool upstream_taint){
 if(!count||count>p.ins.size())reject(0,"prefix count");
 Bank bank{};
 for(unsigned j=0;j<count;++j){
  const auto& d=p.ins[j];auto next=bank[d.dst];
  auto read=[&](const Src& src,unsigned lane){
   const auto& r=src.type==0?bank[src.index]:src.type==1?(d.input==4?endpoint:normal):d.literal;
   const auto k=src.sw[lane];if(!(r.mask>>k&1))reject(d.slot,"undefined lane");
   const U v=r.bits[k];if(!valid(v))reject(d.slot,"numeric domain");
   return src.neg?v^0x80000000u:v;
  };
  if(d.op==0x3b){
   if(mode==Model::strict)reject(d.slot,"DIVSQ strict unsupported");
   for(unsigned k=0;k<4;++k)if(d.mask>>k&1)next.bits[k]=divsq(read(d.src[0],k),read(d.src[1],k),d.slot);
  }else if(d.op==5){std::array<U,3>a{},b{};for(unsigned k=0;k<3;++k){a[k]=read(d.src[0],k);b[k]=read(d.src[1],k);}
   const U z=dot3(a,b,mode,d.slot);
   for(unsigned k=0;k<4;++k)if(d.mask>>k&1)next.bits[k]=z;
  }else for(unsigned k=0;k<4;++k)if(d.mask>>k&1){
   if(d.op==1)next.bits[k]=read(d.src[0],k);
   else if(d.op==9)next.bits[k]=maximum(read(d.src[0],k),read(d.src[1],k),mode,d.slot);
   else next.bits[k]=add_op(read(d.src[0],k),read(d.src[1],k),mode,d.slot);
  }
  next.mask|=d.mask;bank[d.dst]=next;
 }
 return {bank,upstream_taint||mode!=Model::strict,count==p.ins.size()?p.next_slot:p.ins[count].slot};
}
}
int main(int argc,char** argv){
 using namespace fp_prefix;
 if(argc!=4)return 2;
 std::ifstream f(argv[1],std::ios::binary);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(f),{}};
 std::string mode=argv[2];if(mode!="strict"&&mode!="separate"&&mode!="fused")return 2;
 auto m=mode=="strict"?Model::strict:mode=="separate"?Model::separate:Model::fused;
 const auto parsed=std::stoul(argv[3]);if(parsed>16)return 2;const auto count=static_cast<unsigned>(parsed);
 try{
  auto p=decode(b);
  for(unsigned n;std::cin>>std::dec>>n;){Reg r,norm;unsigned upstream=0;std::cin>>std::hex>>upstream>>r.mask;if(upstream>1)return 3;for(auto& x:r.bits)std::cin>>x;std::cin>>norm.mask;for(auto& x:norm.bits)std::cin>>x;
   if(!std::cin)return 3;
   try{auto out=evaluate(p,r,norm,m,count,upstream!=0);std::cout<<std::dec<<n<<" OK "<<out.uncalibrated<<" "<<out.boundary;
    for(auto& x:out.bank){std::cout<<" "<<std::hex<<x.mask;for(auto v:x.bits)std::cout<<" "<<v;}std::cout<<"\n";
   }catch(const Error& e){std::cout<<std::dec<<n<<" REFUSE "<<e.slot<<" "<<e.what()<<"\n";}
  }
 }catch(const Error& e){std::cout<<"DECODE REFUSE "<<e.slot<<" "<<e.what()<<"\n";return 1;}
}
