// Pinned original FPU diagnostic. Production loader, ordinary execution;
// independent exact FESD witnesses and unsupported provider-free channel.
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
    const auto first=spu.run(225);
    if(first.reason!=Stop::budget||first.retired!=225||spu.pc!=0x408||spu.local.read(0x408,4)!=0x77000107)
        throw std::runtime_error("pinned natural prefix changed");
    constexpr Spu::Quad input{},before_flags{0,0x2c00,0,0};
    constexpr unsigned prefixes[]{225,232,239,246},pcs[]{0x408,0x424,0x440,0x45c};
    unsigned retired=225,conversions=0;
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(;;){
        if(retired>254)throw std::runtime_error("next natural stop changed");
        const auto opcode=static_cast<U>(spu.local.read(spu.pc,4));
        if((opcode>>21)==0x3b8){
            const auto rd=opcode&127u,ra=(opcode>>7)&127u;
            const auto old=spu.gpr;auto want=old;
            const auto status=spu.floating_status();
            const auto pc=spu.pc;
            if(conversions>=4||retired!=prefixes[conversions]||pc!=pcs[conversions]||
               old[ra]!=input||status!=before_flags||((opcode>>14)&127u))
                throw std::runtime_error("natural FESD operands changed");
            want[rd]={}; // exact +0/+0 from left source words
            if(negative&&!conversions)want[rd][0]^=1;
            for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
            const auto r=spu.step();
            if(r.reason!=Stop::running||r.retired!=1||r.pc!=pc||r.opcode!=opcode||
               spu.pc!=pc+4||spu.gpr!=want||spu.floating_status()!=status)
                throw std::runtime_error("FESD real-state oracle mismatch");
            for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
                throw std::runtime_error("FESD changed memory");
            std::cout<<"prefix="<<retired<<" pc=0x"<<std::hex<<pc<<std::dec
                     <<" FESD +0/+0 result=00000000000000000000000000000000 FPSCR=0000000000002c000000000000000000 state=exact local_store=unchanged\n";
            ++conversions;++retired;continue;
        }
        const auto follow=spu.step();
        if(follow.reason==Stop::running){++retired;continue;}
        if(follow.reason!=Stop::unsupported||follow.retired||follow.pc!=0x4170||
           follow.opcode!=0x01e00e82||retired!=254)
            throw std::runtime_error("next natural stop changed");
        break;
    }
    if(conversions!=4)throw std::runtime_error("missing natural FESD operations");
    const auto blocked_regs=spu.gpr;const auto blocked_flags=spu.floating_status();
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    const auto retry=spu.step();
    if(retry.reason!=Stop::unsupported||retry.retired||spu.pc!=0x4170||spu.gpr!=blocked_regs||spu.floating_status()!=blocked_flags)
        throw std::runtime_error("provider-free RCHCNT rejection not atomic");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("RCHCNT rejection changed memory");
    std::cout<<"stop=unsupported-instruction pc=0x4170 opcode=0x01e00e82 retired=254\n";
    std::cout<<"RCHCNT channel29 provider-free explicitly refused, full state unchanged\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
