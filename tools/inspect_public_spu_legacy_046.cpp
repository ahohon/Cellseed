// Pinned original ELF diagnostic. Uses the real standalone loader; no guest state
// is modified except by its ordinary execution. Wrapper verifies whole file SHA.
#include "cellseed/spu_elf.hpp"
#include <algorithm>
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
    const unsigned entry=alu?0xd0:0xf0, prefix=alu?72:36, boundary=alu?0x1b0:0xb8,
        instruction=alu?0x3b810102:0x3b940203, last=alu?127:40,
        last_pc=alu?0x28c:0xb0, last_opcode=alu?0x19008182:0x35200180;
    std::vector<std::uint8_t> v(static_cast<std::size_t>(length));in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(v.data()),static_cast<std::streamsize>(v.size())))throw std::runtime_error("read failed");
    Spu spu;
    const auto elf=load_spu_elf(v,spu.local,SpuElfNoteProfile::legacy_fixed32);
    if(!elf||elf.entry!=entry)throw std::runtime_error("pinned entry/load changed");
    // Independently compare every LS byte with the two original PT_LOAD mappings.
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
    const auto before=spu.gpr;const auto flags=spu.floating_status();
    std::vector<std::uint8_t> memory(Spu::local_size);
    for(unsigned i=0;i<memory.size();++i)memory[i]=static_cast<std::uint8_t>(spu.local.read(i,1));
    std::array<std::uint8_t,16> expected{};
    const auto rd=instruction&127u,ra=(instruction>>7)&127u,rb=(instruction>>14)&127u;
    for(unsigned i=0;i<16;++i)expected[i]=static_cast<std::uint8_t>(before[ra][i/4]>>(24-8*(i%4)));
    const unsigned count=before[rb][0]%16u;
    std::rotate(expected.begin(),expected.begin()+count,expected.end());
    if(negative)expected[0]^=1;
    auto want=before;want[rd]={};
    for(unsigned i=0;i<16;++i)want[rd][i/4]=want[rd][i/4]*256u+expected[i];
    const auto next=spu.step();
    if(next.reason!=Stop::running||next.retired!=1||next.pc!=boundary||next.opcode!=instruction||spu.pc!=boundary+4)
        throw std::runtime_error("ROTQBY retirement mismatch");
    if(spu.gpr!=want||spu.floating_status()!=flags)throw std::runtime_error("ROTQBY real-state oracle mismatch");
    for(unsigned i=0;i<memory.size();++i)if(spu.local.read(i,1)!=memory[i])throw std::runtime_error("ROTQBY changed memory");
    std::cout<<"entry=0x"<<std::hex<<entry<<std::dec<<" prefix="<<prefix<<" load=exact ROTQBY_count="<<count<<" result=";
    for(auto byte:expected)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(byte);
    std::cout<<std::dec<<" state=exact local_store=unchanged\n";
    unsigned rotations=1, nonzero=unsigned(count!=0), retired=prefix+1;
    for(;;){
        if(retired>last)throw std::runtime_error("next natural stop changed");
        const auto opcode=static_cast<U>(spu.local.read(spu.pc,4));
        if(retired==last){
            if(spu.pc!=last_pc||opcode!=last_opcode)throw std::runtime_error("next natural boundary changed");
            break;
        }
        if((opcode>>21)==0x1dc){
            const auto ld=opcode&127u,la=(opcode>>7)&127u,lb=(opcode>>14)&127u;
            const auto old=spu.gpr;auto oracle=old;
            const auto oldflags=spu.floating_status();
            const auto pc=spu.pc;
            std::array<std::uint8_t,16> bytes{};
            for(unsigned k=0;k<16;++k)bytes[k]=static_cast<std::uint8_t>(old[la][k/4]>>(24-8*(k%4)));
            const unsigned n=old[lb][0]%16u;
            std::rotate(bytes.begin(),bytes.begin()+n,bytes.end());
            oracle[ld]={};
            for(unsigned k=0;k<16;++k)oracle[ld][k/4]=oracle[ld][k/4]*256u+bytes[k];
            for(unsigned k=0;k<memory.size();++k)memory[k]=static_cast<std::uint8_t>(spu.local.read(k,1));
            const auto r=spu.step();
            if(r.reason!=Stop::running||r.retired!=1||r.pc!=pc||r.opcode!=opcode||spu.pc!=pc+4||
               spu.gpr!=oracle||spu.floating_status()!=oldflags)
                throw std::runtime_error("later ROTQBY real-state mismatch");
            for(unsigned k=0;k<memory.size();++k)if(spu.local.read(k,1)!=memory[k])
                throw std::runtime_error("later ROTQBY changed memory");
            ++rotations;nonzero+=unsigned(n!=0);++retired;
        }else{
            const auto r=spu.step();
            if(r.reason==Stop::running){++retired;continue;}
            throw std::runtime_error("unexpected stop before historical boundary");
        }
    }
    std::cout<<"ROTQBY real-state checks="<<rotations<<" nonzero-count="<<nonzero<<" full-LS=unchanged\n";
    std::cout<<"boundary pc=0x"<<std::hex<<last_pc<<" opcode=0x"<<last_opcode<<std::dec<<" retired="<<retired<<"\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
