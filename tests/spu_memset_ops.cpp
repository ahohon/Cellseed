#include "cellseed/cpu.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace cellseed;using Q=Spu::Quad;using B=std::array<std::uint8_t,16>;
#define CHECK(e) do{if(!(e)){std::cerr<<"SPU memset ISA check failed at "<<__LINE__<<'\n';std::exit(1);}}while(false)
static std::int64_t sx32(std::uint32_t x){return std::int64_t{x}-(x>=0x80000000u?0x100000000ll:0ll);}
static void step(Spu& s,std::uint32_t word){
    s.pc=0;s.local.write(0,4,word);auto r=s.step();CHECK(r.reason==Stop::running && r.retired==1 && s.pc==4);
}
static B bytes(const Q& q){
    B b{};for(unsigned i=0;i<16;++i)b[i]=static_cast<std::uint8_t>(q[i/4]>>(24-8*(i%4)));return b;
}
int main(){
    Spu s;
    for(unsigned half=0;half<=0xffff;++half){
        step(s,0x41800000u|(half<<7)|85);
        for(auto word:s.gpr[85])CHECK((word>>16)==half && (word&0xffff)==half);
    }
    for(unsigned raw=0;raw<1024;++raw)for(unsigned dest:{3u,76u})for(unsigned op:{0x0cu,0x14u,0x4cu}){
        const int signed_i=static_cast<int>(raw)-(raw>=512?1024:0);
        const auto u=static_cast<std::uint32_t>(signed_i);
        for(Q a:{Q{u,u-1,u+1,0},Q{0x80000000,0x7fffffff,0xffffffff,0x40000000}}){
            s.gpr[76]=a;step(s,(op<<24)|(raw<<14)|(76u<<7)|dest);
            for(unsigned i=0;i<4;++i){
                auto expected=op==0x0c?u-a[i]:op==0x14?(u&a[i]):sx32(a[i])>signed_i?0xffffffffu:0u;
                CHECK(s.gpr[dest][i]==expected);
            }
        }
    }
    for(unsigned op:{0x1ddu,0x1dfu})for(unsigned arg=0;arg<32;++arg)
        for(unsigned b:{76u,77u})for(unsigned dest:{3u,76u,77u}){
            const auto upper=(arg%2)?0xffff0000u:0x80000000u;
            s.gpr[76]={0xdeadbe00u|arg,0x12345678,0x9abcdef0,0x03040506};
            s.gpr[77]={upper|arg,0x573fa106,0x87654321,0xc0ffee00};
            auto v=bytes(s.gpr[76]);B out{};
            // Reference uses ordinary array moves (no modulo indexing into the source).
            unsigned count=s.gpr[b][0]%32;
            if(op==0x1dd)count=(32-count)%32;
            if(count<16){
                if(op==0x1dd)std::copy_n(v.begin(),16-count,out.begin()+count);
                else std::copy(v.begin()+count,v.end(),out.begin());
            }
            step(s,(op<<21)|(b<<14)|(76u<<7)|dest);CHECK(bytes(s.gpr[dest])==out);
        }
    // ROTQMBYI is now implemented; verify exact immediate semantics and full state.
    // Raw I7=0 preserves all bytes, I7=126 (-2) shifts right by two bytes.
    for (unsigned imm : {0u,126u}) for (unsigned dest : {3u,76u}) {
        s.gpr[76]={0x01020304,0x05060708,0x090a0b0c,0x0d0e0f10};
        auto want=s.gpr;
        want[dest]=imm==0?Q{0x01020304,0x05060708,0x090a0b0c,0x0d0e0f10}:
                          Q{0x00000102,0x03040506,0x0708090a,0x0b0c0d0e};
        auto fps=s.floating_status();
        const auto opcode=(0x1fdu<<21)|(imm<<14)|(76u<<7)|dest;
        s.pc=0;s.local.write(0,4,opcode);auto r=s.step();
        CHECK(r.reason==Stop::running && r.retired==1 && r.pc==0 && r.opcode==opcode &&
              s.pc==4 && s.gpr==want && s.floating_status()==fps && s.local.read(0,4)==opcode);
    }
    std::cout<<"SPU memset ISA: all 65536 ILH, all I10/shift counts, preferred lane, aliases and signed limits passed\n";
}
