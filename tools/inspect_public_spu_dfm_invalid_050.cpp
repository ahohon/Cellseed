// Pinned original FPU diagnostic. Ordinary production loader and execution;
// exact invalid infinity*zero -> default QNaN and INV, no NaN propagation.
#include "cellseed/spu_elf.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <string_view>
using namespace cellseed;
int main(int argc,char** argv)try{
    if(argc!=2&&argc!=3)throw std::runtime_error("expected pinned ELF path, optional negative control");
    const bool negative=argc==3;
    if(negative&&std::string_view(argv[2])!="--bad-oracle")throw std::runtime_error("invalid argument");
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
    if(!in||in.tellg()!=30260)throw std::runtime_error("wrong pinned size");
    std::vector<std::uint8_t> v(30260);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(v.data()),static_cast<std::streamsize>(v.size())))throw std::runtime_error("read failed");
    Spu spu;
    const auto elf=load_spu_elf(v,spu.local,SpuElfNoteProfile::legacy_fixed32);
    if(!elf||elf.entry!=0xf0)throw std::runtime_error("pinned entry/load changed");
    for(unsigned i=0;i<Spu::local_size;++i){
        std::uint8_t expect=0;
        if(i>=0x80&&i<0x48b0)expect=v[0x100+i-0x80];
        if(i>=0x4900&&i<0x4aa0)expect=v[0x4980+i-0x4900];
        if(spu.local.read(i,1)!=expect)throw std::runtime_error("loader exact-LS mismatch");
    }
    spu.pc=elf.entry;
    const auto first=spu.run(85);
    if(first.reason!=Stop::budget||first.retired!=85||spu.pc!=0x210||spu.local.read(0x210,4)!=0x59c08182)
        throw std::runtime_error("pinned natural prefix changed");
    const auto old=spu.gpr;auto oracle=old;
    const auto flags=spu.floating_status();
    constexpr Spu::Quad input{0x7ff00000u,0,0,0},before_flags{0,0x2800,0,0};
    if(old[3]!=input||old[2]!=Spu::Quad{}||flags!=before_flags)throw std::runtime_error("pinned natural DFM inputs changed");
    // Slice 0 is +inf*+0, default positive QNaN per IBM §9.2, INV
    // per §9.2.2. No input NaN, no NaN-propagation or INX addition.
    // Slice 1 is exact +0*+0. Prior overflow/inexact remain sticky.
    oracle[2]={0x7ff80000u,0,0,0};
    auto expected_flags=flags;expected_flags[1]|=0x0400u;
    if(negative)oracle[2][0]^=1;
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    const auto r=spu.step();
    if(r.reason!=Stop::running||r.retired!=1||r.pc!=0x210||r.opcode!=0x59c08182||spu.pc!=0x214||
       spu.gpr!=oracle||spu.floating_status()!=expected_flags)
        throw std::runtime_error("DFM invalid real-state oracle mismatch");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("DFM invalid changed memory");
    auto print=[](const Spu::Quad& q){for(auto word:q)std::cout<<std::hex<<std::setw(8)<<std::setfill('0')<<word;};
    std::cout<<"entry=0xf0 prefix=85 load=exact DFM input_a=";print(old[3]);
    std::cout<<" input_b=";print(old[2]);
    std::cout<<" result=";print(spu.gpr[2]);
    std::cout<<" FPSCR=";print(spu.floating_status());
    std::cout<<std::dec<<" state=exact local_store=unchanged\n";
    const auto blocked_regs=spu.gpr;const auto blocked_flags=spu.floating_status();
    const auto follow=spu.step();
    if(follow.reason!=Stop::unsupported||follow.retired||follow.pc!=0x214||follow.opcode!=0x77200104||
       spu.pc!=0x214||spu.gpr!=blocked_regs||spu.floating_status()!=blocked_flags)
        throw std::runtime_error("next natural FRDS stop changed");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("FRDS rejection changed memory");
    std::cout<<"stop=unsupported-instruction pc=0x214 opcode=0x77200104 retired=86\n";
    std::cout<<"FRDS QNaN explicitly refused, full state unchanged\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
