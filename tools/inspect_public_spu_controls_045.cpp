// Diagnostic only: this pinned public ELF has a nonloaded SPUNAME note
// not supported by the production standalone loader. Never modify the ELF
// or make that rejection a success. The companion verifier authenticates bytes.
#include "cellseed/cpu.hpp"
#include <array>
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
    if(!in||in.tellg()!=122932)throw std::runtime_error("wrong pinned size");
    std::vector<std::uint8_t> v(122932);in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(v.data()),static_cast<std::streamsize>(v.size())))throw std::runtime_error("read failed");
    auto be=[&](unsigned off,unsigned n){
        U value=0;
        if(off>v.size()||n>v.size()-off)throw std::runtime_error("invalid offset");
        while(n--)value=value*256u+v[off++];
        return value;
    };
    if(be(0,4)!=0x7f454c46||be(4,4)!=0x01020100||be(8,4)||be(12,4)||be(16,2)!=2||be(18,2)!=23||
       be(20,4)!=1||be(24,4)!=0xd0||be(28,4)!=52||be(36,4)!=0||be(40,2)!=52||be(42,2)!=32||be(44,2)!=3)
        throw std::runtime_error("wrong ELF header");
    constexpr std::array<std::array<U,8>,3> ph{{
        {{1,0x100,0x80,0x80,0x18460,0x18460,5,0x80}},
        {{1,0x18580,0x18500,0x18500,0x80,0x1f0,6,0x80}},
        {{4,0x18600,0,0,0x34,0x34,4,0x10}},
    }};
    for(unsigned i=0;i<ph.size();++i)for(unsigned j=0;j<8;++j)
        if(be(52+i*32+j*4,4)!=ph[i][j])throw std::runtime_error("wrong pinned program header");
    Spu spu;spu.pc=0xd0;
    for(unsigned i=0;i<2;++i){
        auto seg=ph[i];const auto off=seg[1],addr=seg[2],f=seg[4],m=seg[5];
        if(off>v.size()||f>v.size()-off||addr>Spu::local_size||m>Spu::local_size-addr||f>m)
            throw std::runtime_error("invalid SPU segment");
        spu.local.copy(addr,std::span(v).subspan(off,f));spu.local.clear(addr+f,m-f);
    }
    const auto first=spu.run(51);
    if(first.reason!=Stop::budget||first.retired!=51||spu.pc!=0x174||spu.local.read(0x174,4)!=0x3ec00084)
        throw std::runtime_error("pinned natural prefix changed");
    const auto before=spu.gpr;const auto flags=spu.floating_status();
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned i=0;i<memory.size();++i)memory[i]=static_cast<std::uint8_t>(spu.local.read(i,1));
    auto step=spu.step();
    std::cout<<"entry=0xd0 CWD_address=0x"<<std::hex<<before[1][0]<<std::dec<<" prefix=51\n";
    if(step.reason==Stop::unsupported){
        if(negative||step.retired||spu.pc!=0x174||spu.gpr!=before||spu.floating_status()!=flags)
            throw std::runtime_error("unexpected baseline state");
        std::cout<<"stop=unsupported-instruction pc=0x174 opcode=0x3ec00084 retired=51\n";
        return 0;
    }
    if(step.reason!=Stop::running||step.retired!=1||step.pc!=0x174||step.opcode!=0x3ec00084||spu.pc!=0x178)
        throw std::runtime_error("CWD retirement mismatch");
    auto want=before;
    constexpr std::array<std::uint8_t,16> empty{16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
    auto ctrl=empty;const unsigned align=(before[1][0]%16u)/4u*4u;
    for(unsigned j=0;j<4;++j)ctrl[align+j]=static_cast<std::uint8_t>(j);
    if(negative)ctrl[0]^=1;
    want[4]={};
    for(unsigned j=0;j<16;++j)want[4][j/4]=want[4][j/4]*256u+ctrl[j];
    if(spu.gpr!=want||spu.floating_status()!=flags)throw std::runtime_error("CWD real-state oracle mismatch");
    for(unsigned i=0;i<memory.size();++i)if(spu.local.read(i,1)!=memory[i])throw std::runtime_error("CWD changed memory");
    std::cout<<"CWD real mask=";
    for(auto byte:ctrl)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(byte);
    std::cout<<std::dec<<" state=exact local_store=unchanged\n";
    const auto next=spu.run(21);
    if(next.reason!=Stop::unsupported||next.retired!=20||next.pc!=0x1b0||next.opcode!=0x3b810102)
        throw std::runtime_error("next natural stop changed");
    std::cout<<"stop=unsupported-instruction pc=0x1b0 opcode=0x3b810102 retired=72\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
