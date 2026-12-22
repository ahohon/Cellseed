#include "cellseed/spu_elf.hpp"
#include "spu_fused_oracle.hpp"
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <vector>
namespace {
using namespace cellseed;
using namespace fused_oracle;
using Q=Spu::Quad;
constexpr unsigned arg=0x3000,out=0x3030,out_end=0x3080;
class Suite {
    Spu base;
    std::vector<U> initial;
    std::mt19937 rng{0x025beef2u};
public:
    unsigned n=0,full_ls=0;
    explicit Suite(const std::vector<std::uint8_t>& elf): initial(Spu::local_size/4) {
        std::vector<std::uint8_t> bg(Spu::local_size);for(auto& x:bg)x=static_cast<std::uint8_t>(rng());
        base.local.copy(0,bg);const auto e=load_spu_elf(elf,base.local);
        if(!e||e.entry!=0x100)throw std::runtime_error("unexpected guest ELF");
        base.pc=e.entry;for(auto& q:base.gpr)for(auto& x:q)x=random();base.gpr[1]={0x3e000,0,0,0};
        for(unsigned j=0;j<initial.size();++j)initial[j]=static_cast<U>(base.local.read(4*j,4));
    }
    U random(){return static_cast<U>(rng());}
    void check(const Q& a,const Q& b,const Q& c) {
        Spu s=base;
        Q flags{((n%16u)<<8)|(random()%8),random()&0x3f07u,random()&0x3f07u,random()&0x0f07u};
        if(n%2==0)for(auto& x:flags)x&=~7u;
        constexpr U scratch=0x3eff0u;
        const auto old=s.gpr[7];s.gpr[7]=flags;s.pc=scratch;s.local.write(scratch,4,0x77400380u);
        if(s.step().reason!=Stop::running||s.floating_status()!=flags)throw std::runtime_error("FPSCR setup mismatch");
        s.gpr[7]=old;s.pc=base.pc;s.local.write(scratch,4,initial[scratch/4]);
        const std::array<Q,3> inputs{a,b,c};
        for(unsigned k=0;k<inputs.size();++k)for(unsigned j=0;j<4;++j)s.local.write(arg+16*k+4*j,4,inputs[k][j]);
        std::array<Q,5> want{},status{};auto accrued=flags;
        constexpr std::array<Op,5> ops{FA,FS,FMA,FMS,FNMS};
        for(unsigned k=0;k<ops.size();++k){
            for(unsigned j=0;j<4;++j){const auto v=eval(ops[k],a[j],b[j],c[j]);want[k][j]=v.bits;accrued[j]|=v.flags;}
            status[k]=accrued;
        }
        constexpr std::array<U,5> entry{0x170,0x178,0x180,0x188,0x190};
        constexpr std::array<U,5> opcode{0x58810183,0x58a10183,0xe0610185,0xf0610185,0xd0610185};
        constexpr std::array<unsigned,4> follow{5,6,6,6};
        const auto pre=s.run(3);
        if(pre.reason!=Stop::budget||pre.retired!=3||pre.pc!=entry[0]||s.pc!=entry[0]||s.floating_status()!=flags)
            throw std::runtime_error("guest prefix mismatch");
        // Observe actual compiler instruction boundaries to prove accrued
        // status after EACH operation, with no guest instruction edits.
        for(unsigned k=0;k<ops.size();++k) {
            if(s.pc!=entry[k]||s.gpr[3]!=a||s.gpr[4]!=b||((k>=2)&&s.gpr[5]!=c))
                throw std::runtime_error("guest argument mismatch");
            const auto v=s.step();
            if(v.reason!=Stop::running||v.retired!=1||v.pc!=entry[k]||v.opcode!=opcode[k]||
               s.gpr[3]!=want[k]||s.floating_status()!=status[k])throw std::runtime_error("kernel instruction result/status mismatch");
            if(k<4) {
                const auto f=s.run(follow[k]);
                if(f.reason!=Stop::budget||f.retired!=follow[k]||s.pc!=entry[k+1]||s.floating_status()!=status[k])
                    throw std::runtime_error("guest return/call boundary mismatch");
                for(unsigned j=0;j<4;++j)if(s.local.read(out+16*k+4*j,4)!=want[k][j])throw std::runtime_error("stored kernel result mismatch");
            }
        }
        const auto r=s.run(100);
        if(r.reason!=Stop::signal||r.detail!=0x2123||r.retired!=4||r.pc!=0x160||s.pc!=0x164||
           s.gpr[3]!=want[2]||s.gpr[1]!=base.gpr[1]||s.floating_status()!=status[4])
            throw std::runtime_error("guest completion mismatch");
        for(unsigned k=0;k<want.size();++k)for(unsigned j=0;j<4;++j)
            if(s.local.read(out+16*k+4*j,4)!=want[k][j])throw std::runtime_error("guest output mismatch");
        for(unsigned j=80;j<128;++j)if(s.gpr[j]!=base.gpr[j])throw std::runtime_error("callee saved register mismatch");
        for(unsigned k=0;k<inputs.size();++k)for(unsigned j=0;j<4;++j)
            if(s.local.read(arg+16*k+4*j,4)!=inputs[k][j])throw std::runtime_error("input overwritten");
        if(s.local.read(arg-4,4)!=initial[arg/4-1]||s.local.read(out_end,4)!=initial[out_end/4])throw std::runtime_error("guard overwritten");
        if(n%32==0){for(unsigned k=0;k<initial.size();++k){const unsigned addr=4*k;if(addr>=arg&&addr<out_end)continue;
            if(s.local.read(addr,4)!=initial[k])throw std::runtime_error("LS modified outside allowed data");}++full_ls;}
        ++n;
    }
};
}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    std::ifstream input(argv[1],std::ios::binary);if(!input)return 2;
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
    try {
        Suite suite(bytes);
        constexpr U edge[]{0,1,0x7fffff,0x00800000u,0x00800001u,0x00ffffffu,0x3effffffu,0x3f000000u,
                           0x3f7fffffu,0x3f800000u,0x3f800001u,0x3f800002u,0x40000000u,0x7f7fffffu,
                           0x7f800000u,0x7f800001u,0x7fffffffu};
        for(U a:edge)for(U b:edge)suite.check({a,a|0x80000000u,a,a|0x80000000u},{b,b,b|0x80000000u,b|0x80000000u},
                                             {0x3f800000u,0x7fffffffu,0xbf800000u,0x00800000u});
        suite.check({0x3f800000u,0x7fffffffu,0x3f800001u,0x00800000u},{0x00800000u,0x40000000u,0x3f800001u,0x3f000000u},
                    {0xbf800000u,0xffffffffu,0xbf800002u,0x00800000u});
        for(unsigned e=0;e<256;++e){
            const U a=(e<<23)|(suite.random()&0x7ffffeu),b=a+1u;
            suite.check({a,a|0x80000000u,a,a|0x80000000u},{a,b|0x80000000u,b,a},{b,b|0x80000000u,0x7fffffffu,0x00800000u});
        }
        for(unsigned k=0;k<4096;++k){Q a{},b{},c{};for(unsigned j=0;j<4;++j){a[j]=suite.random();b[j]=suite.random();c[j]=suite.random();}suite.check(a,b,c);}
        std::cout<<"SPU compiled fused: "<<suite.n<<" ELF runs, "<<suite.n*5<<" kernel calls, "<<suite.full_ls<<" full local-store comparisons\n";
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
