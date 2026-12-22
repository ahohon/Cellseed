// Pinned original ELF diagnostic: real opt-in standalone loader, ordinary
// interpreter, independent full-state checks at genuine AH/BISL instructions.
// Companion Python wrapper authenticates entire original file bytes.
#include "cellseed/spu_elf.hpp"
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
    if(!in)throw std::runtime_error("read failed");
    const auto length=in.tellg();
    if(length!=122932&&length!=30260)throw std::runtime_error("wrong pinned size");
    const bool alu=length==122932;
    const unsigned entry=alu?0xd0:0xf0,prefix=alu?127:40,boundary=alu?0x28c:0xb0,
        instruction=alu?0x19008182:0x35200180,last=alu?163:67,
        last_pc=alu?0x16d30:0x1c8,last_opcode=alu?0x01e00e82:0x59c08182;
    std::vector<std::uint8_t> v(static_cast<std::size_t>(length));in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(v.data()),static_cast<std::streamsize>(v.size())))throw std::runtime_error("read failed");
    Spu spu;
    const auto elf=load_spu_elf(v,spu.local,SpuElfNoteProfile::legacy_fixed32);
    if(!elf||elf.entry!=entry)throw std::runtime_error("pinned entry/load changed");
    for(unsigned i=0;i<Spu::local_size;++i){
        std::uint8_t expect=0;
        if(i>=0x80&&i<(alu?0x184e0u:0x48b0u))expect=v[0x100+i-0x80];
        if(alu&&i>=0x18500&&i<0x18580)expect=v[0x18580+i-0x18500];
        if(!alu&&i>=0x4900&&i<0x4aa0)expect=v[0x4980+i-0x4900];
        if(spu.local.read(i,1)!=expect)throw std::runtime_error("loader exact-LS mismatch");
    }
    spu.pc=elf.entry;
    const auto first=spu.run(prefix);
    if(first.reason!=Stop::budget||first.retired!=prefix||spu.pc!=boundary||spu.local.read(boundary,4)!=instruction)
        throw std::runtime_error("pinned natural prefix changed");
    unsigned ah=0,bisl=0,retired=prefix;
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(;;){
        if(retired>last)throw std::runtime_error("next natural stop changed");
        const auto opcode=static_cast<U>(spu.local.read(spu.pc,4)),op=opcode>>21;
        if(retired==last){
            if(spu.pc!=last_pc||opcode!=last_opcode)throw std::runtime_error("next natural boundary changed");
            break;
        }
        if(op==0x0c8||op==0x1a9){
            const auto rd=opcode&127u,ra=(opcode>>7)&127u,rb=(opcode>>14)&127u;
            const auto old=spu.gpr;auto oracle=old;
            const auto oldflags=spu.floating_status();
            const auto pc=spu.pc;
            U next=(pc+4)%Spu::local_size;
            if(op==0x0c8){
                std::array<unsigned,8> result{};
                for(unsigned k=0;k<8;++k){
                    unsigned x=(old[ra][k/2]>>(k%2?0:16))%65536u,
                             y=(old[rb][k/2]>>(k%2?0:16))%65536u;
                    result[k]=(x+y)%65536u;
                }
                oracle[rd]={};
                for(unsigned k=0;k<8;++k)oracle[rd][k/2]=oracle[rd][k/2]*65536u+result[k];
                ++ah;
            }else{
                if(rb)throw std::runtime_error("unexpected real BISL control bits");
                oracle[rd]={next,0,0,0};
                next=(old[ra][0]%Spu::local_size)/4*4;
                ++bisl;
            }
            if(negative&&retired==prefix)oracle[rd][0]^=1;
            for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
            const auto r=spu.step();
            if(r.reason!=Stop::running||r.retired!=1||r.pc!=pc||r.opcode!=opcode||spu.pc!=next||
               spu.gpr!=oracle||spu.floating_status()!=oldflags)
                throw std::runtime_error("AH/BISL real-state oracle mismatch");
            for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
                throw std::runtime_error("AH/BISL changed memory");
            if(retired==prefix){
                std::cout<<"entry=0x"<<std::hex<<entry<<std::dec<<" prefix="<<prefix<<" load=exact "
                         <<(op==0x0c8?"AH":"BISL")<<" result=";
                for(auto word:oracle[rd])std::cout<<std::hex<<std::setw(8)<<std::setfill('0')<<word;
                std::cout<<" next=0x"<<next<<std::dec<<" state=exact local_store=unchanged\n";
            }
            ++retired;
        }else{
            const auto r=spu.step();
            if(r.reason==Stop::running){++retired;continue;}
            throw std::runtime_error("unexpected stop before historical boundary");
        }
    }
    std::cout<<"real-state AH="<<ah<<" BISL="<<bisl<<" full-LS=unchanged\n";
    std::cout<<"boundary pc=0x"<<std::hex<<last_pc<<" opcode=0x"<<std::setw(8)<<std::setfill('0')<<last_opcode<<std::dec<<" retired="<<retired<<"\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
