// Pinned original FPU diagnostic. Ordinary production loader and execution;
// exact FRDS conversion of genuine DFM overflow result and signed-zero lane.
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
    const auto first=spu.run(68);
    if(first.reason!=Stop::budget||first.retired!=68||spu.pc!=0x1cc||spu.local.read(0x1cc,4)!=0x77200104)
        throw std::runtime_error("pinned natural prefix changed");
    const auto old=spu.gpr;auto oracle=old;
    const auto flags=spu.floating_status();
    constexpr Spu::Quad input{0x7ff00000u,0,0,0},before_flags{0,0x2800,0,0};
    if(old[2]!=input||flags!=before_flags)throw std::runtime_error("pinned natural FRDS inputs changed");
    // +inf converts exactly to binary32 +inf, +0 to +0, no new flags.
    oracle[4]={0x7f800000u,0,0,0};
    if(negative)oracle[4][0]^=1;
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    const auto r=spu.step();
    if(r.reason!=Stop::running||r.retired!=1||r.pc!=0x1cc||r.opcode!=0x77200104||spu.pc!=0x1d0||
       spu.gpr!=oracle||spu.floating_status()!=flags)
        throw std::runtime_error("FRDS real-state oracle mismatch");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("FRDS changed memory");
    auto print=[](const Spu::Quad& q){for(auto word:q)std::cout<<std::hex<<std::setw(8)<<std::setfill('0')<<word;};
    std::cout<<"entry=0xf0 prefix=68 load=exact FRDS input=";print(old[2]);
    std::cout<<" result=";print(spu.gpr[4]);
    std::cout<<" FPSCR=";print(spu.floating_status());
    std::cout<<std::dec<<" sticky-only state=exact local_store=unchanged\n";
    // The second genuine FRDS is -infinity/+0; check it independently too.
    unsigned retired=69,conversions=1;
    for(;;){
        if(retired>85)throw std::runtime_error("next natural stop changed");
        const auto opcode=static_cast<U>(spu.local.read(spu.pc,4));
        if((opcode>>21)==0x3b9){
            const auto rd=opcode&127u,ra=(opcode>>7)&127u;
            const auto prior=spu.gpr;auto want=prior;
            constexpr Spu::Quad input2{0xfff00000u,0,0,0};
            const auto prior_status=spu.floating_status();
            if(retired!=76||spu.pc!=0x1ec||opcode!=0x77200104||prior[ra]!=input2||prior_status!=before_flags)
                throw std::runtime_error("second natural FRDS prefix changed");
            want[rd]={0xff800000u,0,0,0};
            for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
            const auto actual=spu.step();
            if(actual.reason!=Stop::running||actual.retired!=1||actual.pc!=0x1ec||actual.opcode!=opcode||
               spu.pc!=0x1f0||spu.gpr!=want||spu.floating_status()!=prior_status)
                throw std::runtime_error("second FRDS real-state oracle mismatch");
            for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
                throw std::runtime_error("second FRDS changed memory");
            std::cout<<"prefix=76 FRDS input=";print(prior[ra]);
            std::cout<<" result=";print(spu.gpr[rd]);
            std::cout<<" FPSCR=";print(spu.floating_status());
            std::cout<<std::dec<<" sticky-only state=exact local_store=unchanged\n";
            ++conversions;++retired;continue;
        }
        const auto follow=spu.step();
        if(follow.reason==Stop::running){++retired;continue;}
        if(follow.reason!=Stop::unsupported||follow.retired||follow.pc!=0x210||
           follow.opcode!=0x59c08182||retired!=85)
            throw std::runtime_error("next natural stop changed");
        break;
    }
    if(conversions!=2)throw std::runtime_error("missing natural FRDS operations");
    // Genuine next DFM is infinity times zero, unsupported invalid case.
    const auto blocked_regs=spu.gpr;const auto blocked_flags=spu.floating_status();
    if(blocked_regs[3]!=input||blocked_regs[2]!=Spu::Quad{}||blocked_flags!=before_flags)
        throw std::runtime_error("pinned invalid DFM inputs changed");
    for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
    const auto retry=spu.step();
    if(retry.reason!=Stop::unsupported||retry.retired||spu.pc!=0x210||spu.gpr!=blocked_regs||spu.floating_status()!=blocked_flags)
        throw std::runtime_error("DFM invalid input rejection not atomic");
    for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
        throw std::runtime_error("DFM rejection changed memory");
    std::cout<<"stop=unsupported-instruction pc=0x210 opcode=0x59c08182 retired=85\n";
    std::cout<<"DFM infinity*zero explicitly refused, full state unchanged\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
