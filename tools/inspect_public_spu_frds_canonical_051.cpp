// Pinned original FPU diagnostic. Production loader, ordinary execution;
// exact positive canonical quiet NaN conversion, no lost payload/flag.
#include "cellseed/spu_elf.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <string_view>
using namespace cellseed;
using U=std::uint32_t;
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
    const auto first=spu.run(86);
    if(first.reason!=Stop::budget||first.retired!=86||spu.pc!=0x214||spu.local.read(0x214,4)!=0x77200104)
        throw std::runtime_error("pinned natural prefix changed");
    const auto old=spu.gpr;auto oracle=old;
    const auto flags=spu.floating_status();
    constexpr Spu::Quad input{0x7ff80000u,0,0,0},before_flags{0,0x2c00,0,0};
    if(old[2]!=input||flags!=before_flags)throw std::runtime_error("pinned natural FRDS inputs changed");
    // Positive canonical quiet input, zero payload, exact single canonical.
    // No quiet/sign/payload loss: no new flags; prior INV remains sticky.
    oracle[4]={0x7fc00000u,0,0,0};
    if(negative)oracle[4][0]^=1;
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    const auto r=spu.step();
    if(r.reason!=Stop::running||r.retired!=1||r.pc!=0x214||r.opcode!=0x77200104||spu.pc!=0x218||
       spu.gpr!=oracle||spu.floating_status()!=flags)
        throw std::runtime_error("FRDS canonical real-state oracle mismatch");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("FRDS canonical changed memory");
    auto print=[](const Spu::Quad& q){for(auto word:q)std::cout<<std::hex<<std::setw(8)<<std::setfill('0')<<word;};
    std::cout<<"entry=0xf0 prefix=86 load=exact FRDS input=";print(old[2]);
    std::cout<<" result=";print(spu.gpr[4]);
    std::cout<<" FPSCR=";print(spu.floating_status());
    std::cout<<std::dec<<" sticky-only state=exact local_store=unchanged\n";
    unsigned retired=87;
    for(;;){
        if(retired>225)throw std::runtime_error("next natural stop changed");
        const auto opcode=static_cast<U>(spu.local.read(spu.pc,4));
        if((opcode>>21)==0x3b9)throw std::runtime_error("unexpected additional FRDS requires proof");
        const auto follow=spu.step();
        if(follow.reason==Stop::running){++retired;continue;}
        if(follow.reason!=Stop::unsupported||follow.retired||follow.pc!=0x408||
           follow.opcode!=0x77000107||retired!=225)
            throw std::runtime_error("next natural stop changed");
        break;
    }
    const auto blocked_regs=spu.gpr;const auto blocked_flags=spu.floating_status();
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    const auto retry=spu.step();
    if(retry.reason!=Stop::unsupported||retry.retired||spu.pc!=0x408||spu.gpr!=blocked_regs||spu.floating_status()!=blocked_flags)
        throw std::runtime_error("FESD rejection not atomic");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("FESD rejection changed memory");
    std::cout<<"stop=unsupported-instruction pc=0x408 opcode=0x77000107 retired=225\n";
    std::cout<<"FESD explicitly refused, full state unchanged\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
