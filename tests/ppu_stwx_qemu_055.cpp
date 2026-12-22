#include "cellseed/cpu.hpp"
#include <iostream>
using namespace cellseed;
std::uint64_t get(unsigned n){std::uint64_t v=0;for(unsigned i=0;i<n;++i){const int c=std::cin.get();if(c<0)throw std::runtime_error("truncated case");v=(v<<8)|static_cast<unsigned>(c);}return v;}
void put(std::uint64_t v,unsigned n){for(unsigned i=n;i;--i)std::cout.put(static_cast<char>((v>>(8*(i-1)))&255));}
int main()try{
    const auto count=get(4);
    if(!count||count>4096)throw std::runtime_error("bad case count");
    for(std::uint64_t test=0;test<count;++test){
        constexpr unsigned data=0x20000,offset=320;
        Ppu p;Memory mem(data+1024);p.pc=0x10000;
        const auto opcode=static_cast<std::uint32_t>(get(4));
        for(auto& x:p.gpr)x=get(8);
        p.cr=static_cast<std::uint32_t>(get(8));p.xer=static_cast<std::uint32_t>(get(8));p.lr=get(8);p.ctr=get(8);
        for(unsigned i=0;i<64;++i)mem.write(data+offset+i,1,get(1));
        mem.write(p.pc,4,opcode);
        const auto r=p.step(mem);if(r.reason!=Stop::running||r.retired!=1)throw std::runtime_error("step failed");
        for(unsigned i=0;i<64;++i)put(mem.read(data+offset+i,1),1);
        for(auto x:p.gpr)put(x,8);
        for(auto value:{std::uint64_t(p.cr),std::uint64_t(p.xer),p.lr,p.ctr})put(value,8);
    }
    if(std::cin.get()!=EOF)throw std::runtime_error("extra test bytes");
    return std::cout?0:1;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
