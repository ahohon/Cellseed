#include "cellseed/spu_elf.hpp"
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>

// External oracles for the original caller + independently assembled Newlib functions.
using namespace cellseed;
using Q=Spu::Quad;
namespace {
constexpr unsigned base=0x2000, input=0x2700, ret=0x10c;
constexpr Q link={ret,0,0,0};
constexpr std::uint32_t lane(unsigned r,unsigned i){return 0x80300000u+(r<<9)+i*13;}
void put(Spu& s,unsigned addr,const Q& data){for(unsigned j=0;j<4;++j)s.local.write(addr+4*j,4,data[j]);}
bool check_case(const std::vector<std::uint8_t>& elf,const Q& arg,const Q& captured,const Q& deeper){
    Spu s;
    auto e=load_spu_elf(elf,s.local);if(!e||e.entry!=0x100)return false;
    for(unsigned reg=0;reg<128;++reg)for(unsigned j=0;j<4;++j)s.gpr[reg][j]=lane(reg,j);
    for(unsigned off=0;off<832;off+=4)s.local.write(base-16+off,4,0xc0ffee12);
    put(s,input,arg);put(s,input+16,captured);put(s,input+32,deeper);
    s.pc=e.entry;
    auto phase=s.run(110);
    if(phase.reason!=Stop::budget||phase.retired!=110||s.pc!=0x2c8||
       s.gpr[0]!=Q{0x1e0,0,0,0}||s.gpr[1]!=deeper||s.gpr[3][0]!=base||s.gpr[4]!=arg)return false;
    // Confirm each guest perturbation actually happened, not just a restore to registers that were untouched.
    for(unsigned i=80;i<128;++i)for(auto word:s.gpr[i])if(word!=0xffffffdbu)return false;
    auto correct_frame=[&]{
        for(unsigned j=0;j<4;++j)if(s.local.read(base-16+j*4,4)!=0xc0ffee12||
                                     s.local.read(base+800+j*4,4)!=0xc0ffee12)return false;
        for(unsigned slot=0;slot<50;++slot)for(unsigned j=0;j<4;++j){
            auto expected=slot==0?link[j]:(slot==1?captured[j]:lane(slot+78,j));
            if(s.local.read(base+16*slot+4*j,4)!=expected)return false;
        }return true;
    };
    if(!correct_frame())return false;
    auto result=s.run(256);
    if(result.reason!=Stop::signal||result.pc!=0x1e4||result.retired!=62||result.detail!=0x2123||
       s.gpr[0]!=link||!correct_frame())return false;
    Q stack=captured;
    // Independent IBM/Newlib implementation-specific SP calculation: only word 1 is adjusted
    // by the difference in preferred stack addresses. Not a generic C requirement.
    stack[1]+=captured[0]-deeper[0];
    if(s.gpr[1]!=stack)return false;
    for(unsigned j=0;j<4;++j)if(s.gpr[3][j]!=(arg[j]==0?1u:arg[j]))return false;
    for(unsigned i=80;i<128;++i)for(unsigned j=0;j<4;++j)if(s.gpr[i][j]!=lane(i,j))return false;
    return true;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);auto length=in.tellg();
    if(!in||length<52||length>1024*1024)return 2;
    in.seekg(0);std::vector<std::uint8_t> data(static_cast<std::size_t>(length));
    if(!in.read(reinterpret_cast<char*>(data.data()),length))return 2;
    const Q captured={0x3f000,0x21000,0x11223344,0xdedcba01};
    const std::array<Q,6> args={Q{37,0,0xfffffff3,0x80000000},Q{0,7,0,0},
        Q{0xfffffff3,0x7fffffff,0,9},Q{0xffffffff,0,0x80000000,3},
        Q{0x80000000,1,0,13},Q{0x7fffffff,0xfffffff4,0,0}};
    for(unsigned i=0;i<args.size();++i){
        auto delta=static_cast<unsigned>(i==0?128:i*16-16);
        const Q deeper={captured[0]-delta,0x20503,0x87654321,0xeca99977};
        if(!check_case(data,args[i],captured,deeper)){
            std::cerr<<"longjmp state mismatch for case "<<i<<'\n';return 1;
        }
    }
    std::cout<<"6/6 real context returns: 172 instructions each; 50 context slots checked before and after, "
                "48 damaged nonvolatile quads restored, SP/link/return value and 32 guard bytes verified\n";
}
