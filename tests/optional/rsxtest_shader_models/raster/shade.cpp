/* Reference-only deferred ideal color evaluation; no discard/side effects in bounded decoded FP. */
#include "fp_engine.generated.hpp"
#include <limits>
#include <map>
using U=uint32_t;
std::vector<uint8_t> input(const std::string& p,size_t limit){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("input open");std::vector<uint8_t>d((std::istreambuf_iterator<char>(f)),{});if(d.size()>limit)throw std::runtime_error("input limit");return d;}
U be(const std::vector<uint8_t>& b,size_t at){return U(b.at(at))<<24|U(b.at(at+1))<<16|U(b.at(at+2))<<8|b.at(at+3);}
void write_be(std::ostream& f,U x){for(int s=24;s>=0;s-=8)f.put(char((x>>s)&255));}
void check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
uint8_t rgb8(U x){
 const U e=(x>>23)&255u,m=x&0x7fffffu;check(e!=255,"nonfinite output");
 if(x>>31||!e)return 0; // negative clamped; positive subnormal always rounds to zero
 if(x>=0x3f800000u)return 255;
 const uint64_t n=uint64_t(0x800000u|m)*255u;const unsigned shift=150-e;
 if(shift>=64)return 0;
 uint64_t q=n>>shift,r=n&((uint64_t(1)<<shift)-1),half=uint64_t(1)<<(shift-1);
 if(r>half||(r==half&&(q&1)))++q;
 check(q<=255,"quantizer range");return uint8_t(q);
}
int main(int argc,char** argv){
 using namespace fp_prefix;
 try{
 check(argc==7,"usage winner-inputs sphere-FP donut-FP texture output-prefix separate-or-fused");
 constexpr size_t surface=1280*720;
 auto records=input(argv[1],surface*48),sf=input(argv[2],640),df=input(argv[3],640),tex=input(argv[4],65536);
 check(records.size()%48==0&&sf.size()==640&&df.size()==640&&tex.size()==65536,"extent");
 const std::string mode=argv[6];check(mode=="separate"||mode=="fused","profile");
 auto m=mode=="separate"?Model::separate:Model::fused;
 auto sp=decode(sf),dp=decode(df);check(sp.ins.size()==29&&dp.ins.size()==29,"instruction count");
 std::vector<uint8_t> rgb(surface*3),mask(surface);
 std::ofstream words(std::string(argv[5])+".rgba-words.bin",std::ios::binary), bad(std::string(argv[5])+".refusals.log");check(words&&bad,"output");
 size_t n=0,ok=0,refused=0,tiny=0,mesh[2]{},prev=0;
 for(size_t at=0;at<records.size();at+=48){++n;
  const auto id=be(records,at),tri=be(records,at+4),z=be(records,at+8);check(id<surface&&tri<4096&&z<0xffffff&&(n==1||id>prev),"record order");prev=id;
  Reg pos{},normal{},uv{};pos.mask=15;normal.mask=7;uv.mask=3;for(unsigned i=0;i<4;++i)pos.bits[i]=be(records,at+12+i*4);for(unsigned i=0;i<3;++i)normal.bits[i]=be(records,at+28+i*4);for(unsigned i=0;i<2;++i)uv.bits[i]=be(records,at+40+i*4);
  write_be(words,id);write_be(words,tri);
  try{
   auto result=evaluate(tri<2048?sp:dp,pos,normal,uv,tex,m,29,true,true);
   const auto& color=result.bank[0];check(result.uncalibrated&&result.used_tex&&result.boundary==40&&color.mask==15&&color.special==0&&color.bits[3]==0x3f800000u,"color shape");
   const std::array<uint8_t,3> c{rgb8(color.bits[0]),rgb8(color.bits[1]),rgb8(color.bits[2])};
   for(unsigned k=0;k<3;++k)rgb[id*3+k]=c[k];
   mask[id]=1;++ok;++mesh[tri>=2048];if(result.used_tiny)++tiny;
   words.put(1);for(auto x:color.bits)write_be(words,x);
  }catch(const Error& e){++refused;mask[id]=2;words.put(0);for(unsigned k=0;k<4;++k)write_be(words,0);
   bad<<id<<" "<<tri<<" "<<e.slot<<" "<<e.what()<<"\n";
  }
 }
 check(words&&bad,"write failure");
 std::ofstream raw(std::string(argv[5])+".rgb.bin",std::ios::binary), mr(std::string(argv[5])+".mask.bin",std::ios::binary);
 raw.write(reinterpret_cast<const char*>(rgb.data()),std::streamsize(rgb.size()));mr.write(reinterpret_cast<const char*>(mask.data()),std::streamsize(mask.size()));check(raw&&mr,"write failure");
 std::cout<<"ideal offline deferred mathematical shader all visible depth winners only, no font\n"
 <<"records "<<n<<" evaluated "<<ok<<" refused "<<refused<<" used_tiny "<<tiny<<" sphere "<<mesh[0]<<" donut "<<mesh[1]<<"\n";
 return refused?3:0;
 }catch(const std::exception& e){std::cerr<<"REFUSE "<<e.what()<<"\n";return 1;}
}
