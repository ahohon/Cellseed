#include "ieee_underflow.hpp"
#include "texture_math.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
#include <string>
namespace fp_prefix {
struct Reg {std::array<U,4> bits{};unsigned mask=0,special=0,tiny=0;};
using Bank=std::array<Reg,4>;
enum class Model{strict,separate,fused};
U word(std::span<const std::uint8_t> b,unsigned i){return (U(b[i])<<8)|b[i+1]|(U(b[i+2])<<24)|(U(b[i+3])<<16);}
struct Src{unsigned type,index;bool neg;std::array<unsigned,4> sw;};
struct Inst{unsigned slot,op,dst,mask,input,count;bool cc_only=false,pred_le=false;std::array<Src,3> src{};Reg literal{};};
struct Program{std::vector<Inst> ins;unsigned next_slot;U next_word;};
Program decode(std::span<const std::uint8_t> b){
 if(b.size()!=640)reject(0,"original bounded 40-slot code");
 Program p{};
 for(unsigned at=0;at<640;at+=16){
  const unsigned slot=at/16;U w=word(b,at),a=word(b,at+4),c=word(b,at+8),d=word(b,at+12);
  Inst x{};x.slot=slot;x.op=(w>>24)&63;x.dst=(w>>1)&63;x.mask=(w>>9)&15;x.input=(w>>13)&15;
  if(slot==38){
   if(w!=0x1700ce04u||a!=0x1c9ca801u||c!=0x0001c800u||d!=0x3fe1c800u)reject(slot,"unsupported TEX shape");
   x.count=1;x.src[0]={1,0,false,{0,1,1,1}};p.ins.push_back(x);continue;
  }
  if(slot==39){
   if(w!=0x04000e01u||a!=0x1c9d4808u||c!=0x00014800u||d!=0x00014804u)reject(slot,"unsupported final MAD/END shape");
   x.count=3;const std::array<U,3> words{a,c,d};
   for(unsigned j=0;j<3;++j){const auto u=words[j];auto& r=x.src[j];r.type=u&3;r.index=(u>>2)&63;r.neg=false;for(unsigned k=0;k<4;++k)r.sw[k]=(u>>(9+2*k))&3;}
   p.ins.push_back(x);continue;
  }
  if(slot==26){
   if(w!=0x4100037eu||a!=0x1c9dfe00u||c!=0x0001c800u||d!=0x0001c800u)reject(slot,"unsupported CC-only MOV");
   x.cc_only=true;x.mask=1;x.count=1;x.src[0]={0,0,false,{3,3,3,3}};p.ins.push_back(x);continue;
  }
  if(slot==32){if(w!=0x01001000u||a!=0x000c0002u||c!=0x0001c800u||d!=0x0001c800u)reject(slot,"unsupported LE predicate MOV");x.pred_le=true;}
  if((w&~0x3f01fe7eu)||x.dst>=4||!x.mask||(x.op!=1&&x.op!=3&&x.op!=5&&x.op!=0x3b&&x.op!=9&&x.op!=0x1d&&x.op!=0x1c&&x.op!=2))reject(slot,"unsupported opcode/control");
  // FP condition TR, identity condition swizzle, full precision/no saturate/scale/abs,
  // identity inactive sources and perspective input field on MOV only in this prefix.
  if((a&0xfffc0000u)!=(x.pred_le?0x000c0000u:0x1c9c0000u)||(c&0xfffc0000u)||(d!=0x0001c800u&&d!=0x3fe1c800u&&d!=0xbfe1c800u))reject(slot,"unsupported condition/control");
  x.count=(x.op==1||x.op==0x1d||x.op==0x1c)?1:2;
  for(unsigned j=0;j<x.count;++j){
   const U u=j?c:a;
   auto& o=x.src[j];o.type=u&3;o.index=(u>>2)&63;o.neg=(u>>17)&1;
   if((u&0x100u)||o.type>2||(o.type==0&&o.index>=4)||(o.type!=0&&o.index))reject(slot,"unsupported source");
   for(unsigned k=0;k<4;++k)o.sw[k]=(u>>(9+2*k))&3;
  }
  bool has_in=false,has_c=false;
  for(unsigned j=0;j<x.count;++j){has_in|=x.src[j].type==1;has_c|=x.src[j].type==2;}
  if(x.op==0x1d||x.op==0x1c){
   if(x.src[0].type!=0||x.src[0].neg)reject(slot,"LG2 source shape");
   for(unsigned k=1;k<4;++k)if(x.src[0].sw[k]!=x.src[0].sw[0])reject(slot,"LG2 scalar source");
  }
  if(x.op==0x3b){
   if((x.src[0].type!=0&&x.src[0].type!=1)||x.src[1].type!=0||x.src[0].neg||x.src[1].neg)reject(slot,"DIVSQ source shape");
   for(unsigned k=1;k<4;++k)if(x.src[1].sw[k]!=x.src[1].sw[0])reject(slot,"DIVSQ scalar denominator");
  }
  if(has_in?(!((x.input==4&&d==0x3fe1c800u)||(x.input==5&&d==0xbfe1c800u))):(x.input||d!=0x0001c800u))reject(slot,"unsupported perspective/input");
  if(x.count==1&&c!=0x0001c800u)reject(slot,"inactive source");
  if(has_c){if(at+32>608)reject(slot,"literal extent");at+=16;x.literal.mask=15;for(unsigned j=0;j<4;++j)x.literal.bits[j]=word(b,at+j*4);}
  p.ins.push_back(x);
 }
 if(p.ins.size()!=29)reject(0,"unexpected prefix count");
 p.next_slot=40;p.next_word=0;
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
U mul_op(U a,U b,Model mode,unsigned pc){
 const auto t=product(a,b,pc);const auto z=rne(t,pc);
 if(mode==Model::strict&&(cmp(scalar(z,pc).magnitude,t.magnitude)||(zero(z)&&t.negative)))reject(pc,"inexact/ambiguous MUL");
 return z;
}
U maximum(U a,U b,Model mode,unsigned pc){
 if(zero(a)&&zero(b)){if(a!=b&&mode==Model::strict)reject(pc,"mixed zero MAX");return a&b;}
 auto key=[](U x){return x>>31?~x:x^0x80000000u;};return key(a)<key(b)?b:a;
}
U mad_op(U a,U b,U c,Model mode,bool tiny,unsigned pc,bool& used_tiny){
 if(mode==Model::strict)return add_op(mul_op(a,b,mode,pc),c,mode,pc);
 if(!tiny){
  if(mode==Model::separate)return add_op(rne(product(a,b,pc),pc),c,mode,pc);
  const std::array<Term,2> terms{product(a,b,pc),scalar(c,pc)};return rne(exact_sum(terms,pc),pc);
 }
 const auto x=split_ieee(a),y=split_ieee(b),z=split_ieee(c);
 const Term product_exact{scaled(x.n*y.n,x.e+y.e,pc),x.neg!=y.neg};
 const Term addend{scaled(z.n,z.e,pc),z.neg};
 U result=0;
 if(mode==Model::separate){
  const U p=rne_ieee_tiny(product_exact,pc);const auto pp=split_ieee(p);
  const std::array<Term,2> terms{{{scaled(pp.n,pp.e,pc),pp.neg},addend}};
  result=rne_ieee_tiny(exact_sum(terms,pc),pc);
  used_tiny|=subnormal(p)||((a&0x7fffffffu)&&(b&0x7fffffffu)&&!(p&0x7fffffffu));
 }else{const std::array<Term,2> terms{product_exact,addend};result=rne_ieee_tiny(exact_sum(terms,pc),pc);}
 used_tiny|=subnormal(a)||subnormal(b)||subnormal(c)||subnormal(result);
 return result;
}
struct Result{Bank bank{};const bool uncalibrated;bool ieee_tiny,used_tiny,used_tex;unsigned boundary,cc_mask;std::array<CC,4> cc;};
Result evaluate(const Program& p,const Reg& endpoint,const Reg& normal,const Reg& uv,std::span<const std::uint8_t> texture,Model mode,unsigned count,bool upstream_taint,bool tiny_enabled){
 if(!count||count>p.ins.size())reject(0,"prefix count");
 Bank bank{};std::array<CC,4> cc{};unsigned cc_mask=0;bool used_tiny=false,used_tex=false;
 for(unsigned j=0;j<count;++j){
  const auto& d=p.ins[j];
  if(d.cc_only){
   if(!(bank[0].mask&8u))reject(d.slot,"undefined CC source");
   const U value=bank[0].bits[3];
   cc[0]=classify(value);cc_mask|=1;continue;
  }
  if(d.pred_le){if(!(cc_mask&1u))reject(d.slot,"undefined predicate");if(!cc_le(cc[0]))continue;}
  auto next=bank[d.dst];
  auto read=[&](const Src& src,unsigned lane){
   const auto& r=src.type==0?bank[src.index]:src.type==1?(d.input==4?endpoint:d.input==5?normal:uv):d.literal;
   const auto k=src.sw[lane];if(!(r.mask>>k&1))reject(d.slot,"undefined lane");
   const U v=r.bits[k];
   if(!valid(v)){
    if(tiny_enabled&&subnormal(v)&&(r.tiny>>k&1u)&&!src.neg&&src.type==0&&((d.slot==34&&d.op==2)||(d.slot==39&&d.op==4)))return v;
    // Only the documented LG2-zero -> -INF lineage may flow to the actual
    // shininess multiply then EX2, never generic arithmetic or external input.
    if(v==0xff800000u&&(r.special>>k&1)&&!src.neg&&src.type==0&&
       ((d.slot==27&&d.op==2)||(d.slot==29&&d.op==0x1c)))return v;
    reject(d.slot,"numeric domain");
   }
   return src.neg?v^0x80000000u:v;
  };
  next.special&=~d.mask;next.tiny&=~d.mask;
  if(d.op==0x17){
   if(mode==Model::strict)reject(d.slot,"TEX strict unsupported");
   if((uv.mask&3u)!=3u)reject(d.slot,"undefined UV");
   try{const auto s=texture_reference::sample(texture,uv.bits[0],uv.bits[1]);
    if(!s.uncalibrated)reject(d.slot,"TEX taint");
    for(unsigned k=0;k<3;++k)if(d.mask>>k&1)next.bits[k]=s.rgba[k];
    used_tex=true;
   }catch(const texture_reference::Error&){reject(d.slot,"TEX domain/footprint");}
  }else if(d.op==4){
   for(unsigned k=0;k<4;++k)if(d.mask>>k&1){
    const U z=mad_op(read(d.src[0],k),read(d.src[1],k),read(d.src[2],k),mode,tiny_enabled,d.slot,used_tiny);
    next.bits[k]=z;if(subnormal(z))next.tiny|=1u<<k;
   }
  }else if(d.op==0x1c){
   if(mode==Model::strict)reject(d.slot,"EX2 strict unsupported");
   const U v=read(d.src[0],0);
   const U z=tiny_enabled?ex2_ieee_tiny(v,d.slot):ex2_math(v,d.slot);
   if(tiny_enabled&&v!=0xff800000u&&v>0xc2fc0000u)used_tiny=true;
   for(unsigned k=0;k<4;++k)if(d.mask>>k&1){next.bits[k]=z;if(subnormal(z))next.tiny|=1u<<k;}
  }else if(d.op==0x1d){
   if(mode==Model::strict)reject(d.slot,"LG2 strict unsupported");
   const U z=lg2_math(read(d.src[0],0),d.slot);
   for(unsigned k=0;k<4;++k)if(d.mask>>k&1){next.bits[k]=z;if(z==0xff800000u)next.special|=1u<<k;}
  }else if(d.op==0x3b){
   if(mode==Model::strict)reject(d.slot,"DIVSQ strict unsupported");
   for(unsigned k=0;k<4;++k)if(d.mask>>k&1)next.bits[k]=divsq(read(d.src[0],k),read(d.src[1],k),d.slot);
  }else if(d.op==5){std::array<U,3>a{},b{};for(unsigned k=0;k<3;++k){a[k]=read(d.src[0],k);b[k]=read(d.src[1],k);}
   const U z=dot3(a,b,mode,d.slot);
   for(unsigned k=0;k<4;++k)if(d.mask>>k&1)next.bits[k]=z;
  }else for(unsigned k=0;k<4;++k)if(d.mask>>k&1){
   if(d.op==1)next.bits[k]=read(d.src[0],k);
   else if(d.op==2){
    U a=read(d.src[0],k),b=read(d.src[1],k);
    if(a==0xff800000u||b==0xff800000u){
     const U finite=a==0xff800000u?b:a;
     if(mode==Model::strict||d.slot!=27||finite<0x00800000u||finite>=0x7f800000u)reject(d.slot,"LG2 special multiply domain");
     next.bits[k]=0xff800000u;next.special|=1u<<k;
    }else if(tiny_enabled&&d.slot==34){
     const U z=multiply_ieee_tiny(a,b,d.slot);next.bits[k]=z;
     if(subnormal(z)){next.tiny|=1u<<k;used_tiny=true;}
     if((a&0x7fffffffu)&&(b&0x7fffffffu)&&!(z&0x7fffffffu))used_tiny=true;
    }else next.bits[k]=mul_op(a,b,mode,d.slot);
   }
   else if(d.op==9)next.bits[k]=maximum(read(d.src[0],k),read(d.src[1],k),mode,d.slot);
   else next.bits[k]=add_op(read(d.src[0],k),read(d.src[1],k),mode,d.slot);
  }
  next.mask|=d.mask;bank[d.dst]=next;
 }
 return {bank,upstream_taint||mode!=Model::strict,tiny_enabled,used_tiny,used_tex,count==p.ins.size()?p.next_slot:p.ins[count].slot,cc_mask,cc};
}
}
int main(int argc,char** argv){
 using namespace fp_prefix;
 if(argc!=5)return 2;
 std::ifstream tf(argv[4],std::ios::binary);std::vector<std::uint8_t> tex{std::istreambuf_iterator<char>(tf),{}};
 std::ifstream f(argv[1],std::ios::binary);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(f),{}};
 std::string mode=argv[2];const bool tiny=mode=="separate-ieee-tiny"||mode=="fused-ieee-tiny";if(mode!="strict"&&mode!="separate"&&mode!="fused"&&!tiny)return 2;
 auto m=mode=="strict"?Model::strict:(mode=="separate"||mode=="separate-ieee-tiny")?Model::separate:Model::fused;
 const auto parsed=std::stoul(argv[3]);if(parsed>29)return 2;const auto count=static_cast<unsigned>(parsed);
 try{
  auto p=decode(b);
  for(unsigned n;std::cin>>std::dec>>n;){Reg r,norm,uv;unsigned upstream=0;std::cin>>std::hex>>upstream>>r.mask;if(upstream>1)return 3;for(auto& x:r.bits)std::cin>>x;std::cin>>norm.mask;for(auto& x:norm.bits)std::cin>>x;std::cin>>uv.mask;for(auto& x:uv.bits)std::cin>>x;
   if(!std::cin)return 3;
   try{auto out=evaluate(p,r,norm,uv,tex,m,count,upstream!=0,tiny);std::cout<<std::dec<<n<<" OK "<<out.uncalibrated<<" "<<out.ieee_tiny<<" "<<out.used_tiny<<" "<<out.used_tex<<" "<<out.boundary;
    std::cout<<" "<<std::hex<<out.cc_mask;for(auto v:out.cc)std::cout<<" "<<unsigned(v);
    for(auto& x:out.bank){std::cout<<" "<<std::hex<<x.mask<<" "<<x.special<<" "<<x.tiny;for(auto v:x.bits)std::cout<<" "<<v;}std::cout<<"\n";
   }catch(const Error& e){std::cout<<std::dec<<n<<" REFUSE "<<e.slot<<" "<<e.what()<<"\n";}
  }
 }catch(const Error& e){std::cout<<"DECODE REFUSE "<<e.slot<<" "<<e.what()<<"\n";return 1;}
}
