#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;using Q=Spu::Quad;
std::uint64_t cases=0, checks=0;
#define C(e) do{++checks;if(!(e))throw std::runtime_error(#e);}while(false)
int main()try{
 Spu seed;seed.local=Memory(128);
 for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
 for(unsigned r=0;r<128;++r)seed.gpr[r]={r,~r,0x12345678+r,r*7};
 seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
 seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
 C(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
 auto check=[&](bool xs,unsigned rt,unsigned ra,unsigned field,Q a){
   auto p=seed;p.gpr[ra]=a;p.pc=4;
   auto expected=p.gpr;
   const U w=(xs?(0x2b6u<<21):(0x5eu<<24))|(field<<14)|(ra<<7)|rt;
   const bool reserved=xs&&field!=0;
   p.local.write(4,4,w);
   if(!reserved)for(unsigned j=0;j<4;++j){
     U v=0;
     if(xs)for(unsigned k:{16u,0u}){const auto byte=(a[j]>>k)&255u;const int value=byte<128?int(byte):int(byte)-256;v|=(U(value)&65535u)<<k;}
     else for(unsigned k:{24u,16u,8u,0u})v|=(((a[j]>>k)&255u)>field%256?255u:0u)<<k;
     expected[rt][j]=v;
   }
   for(bool single:{false,true}){
     auto s=p;auto z=s.run(0);C(z.reason==Stop::budget&&!z.retired&&s.pc==4&&s.gpr==p.gpr&&s.floating_status()==p.floating_status()&&s.local.flat_bytes_equal(p.local));
     auto r=single?s.step():s.run(1);
     C(r.reason==(reserved?Stop::unsupported:single?Stop::running:Stop::budget)&&r.retired==(reserved?0:1)&&s.pc==(reserved?4:8)&&s.gpr==expected&&s.floating_status()==p.floating_status()&&s.local.flat_bytes_equal(p.local));
    }
    ++cases;
 };
 // Every immediate encoding crossed with every source byte in 16 distinct lane slots.
 for(unsigned imm=0;imm<1024;++imm)for(unsigned block=0;block<16;++block){
   Q a{};for(unsigned i=0;i<16;++i)a[i/4]|=((block*16+i)&255u)<<((3-i%4)*8);
   check(false,imm%128,imm%128,imm,a);
   check(false,(imm+block+1)%128,imm%128,imm,a);
 }
 // All source/destination register pairs with all low-byte sign patterns and varied ignored high bytes.
 for(unsigned ra=0;ra<128;++ra)for(unsigned rt=0;rt<128;++rt){
   Q a{};for(unsigned j=0;j<4;++j)a[j]=((ra*2+j*13)%256<<24)|((rt*2+j*17)%256<<16)|((rt+j*11)%256<<8)|((ra+rt+j*31)%256);
   check(false,rt,ra,(ra*128+rt)%1024,a);check(true,rt,ra,0,a);
 }
 for(unsigned raw=0;raw<65536;++raw){Q a{(raw<<16)|((raw+77)%65536),((raw^0xffffu)<<16)|raw,raw*65537u,0x80000000u^raw};check(true,raw%128,raw%128,0,a);}
 for(unsigned rb=1;rb<128;++rb)for(unsigned ra=0;ra<128;++ra){check(true,ra,ra,rb,{0x807fff00,0x00ff7f80,1,~1u});check(true,(ra+1)%128,ra,rb,{0x807fff00,0x00ff7f80,1,~1u});}
 std::cout<<"CLGTBI/XSBH "<<cases<<" independent vectors "<<checks<<" full-state checks PASS\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
