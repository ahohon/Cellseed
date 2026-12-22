#include "cellseed/spu_elf.hpp"
#include "spu_convert_oracle.hpp"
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
using namespace convert_oracle;
using Q=Spu::Quad;
constexpr unsigned arg=0x3000,out=0x3020,out_end=0x30a0;
class Suite {
    Spu base;
    std::vector<U> initial;
    std::mt19937 rng{0x027ca57u};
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
    void check(const Q& a,const Q& b) {
        Spu s=base;
        Q flags{((n%16u)<<8)|(random()%8),random()&0x3f07u,random()&0x3f07u,random()&0x0f07u};
        if(n%2==0)for(auto& x:flags)x&=~7u;
        constexpr U scratch=0x3eff0u;
        const auto old=s.gpr[7];s.gpr[7]=flags;s.pc=scratch;s.local.write(scratch,4,0x77400380u);
        if(s.step().reason!=Stop::running||s.floating_status()!=flags)throw std::runtime_error("FPSCR setup mismatch");
        s.gpr[7]=old;s.pc=base.pc;s.local.write(scratch,4,initial[scratch/4]);
        for(unsigned j=0;j<4;++j){s.local.write(arg+4*j,4,a[j]);s.local.write(arg+16+4*j,4,b[j]);}
        constexpr std::array<Op,8> ops{CSFLT,CSFLT,CUFLT,CUFLT,CFLTS,CFLTS,CFLTU,CFLTU};
        constexpr std::array<unsigned,8> scales{0,127,0,127,0,16,0,127};
        constexpr std::array<U,8> words{0x76a6c183,0x76870183,0x76e6c183,0x76c70183,0x762b4183,0x76274183,0x766b4183,0x764b8183};
        std::array<Q,8> want{},status{};auto accrued=flags;
        for(unsigned k=0;k<ops.size();++k) {
            for(unsigned j=0;j<4;++j){const auto v=eval(ops[k],k<4?a[j]:b[j],scales[k]);want[k][j]=v.bits;accrued[j]|=v.flags;}
            status[k]=accrued;
        }
        const auto entry=[](unsigned k){return 0x170u+8u*k;};
        const auto pre=s.run(2);
        if(pre.reason!=Stop::budget||pre.retired!=2||pre.pc!=entry(0)||s.pc!=entry(0)||s.floating_status()!=flags)
            throw std::runtime_error("guest prefix mismatch");
        for(unsigned k=0;k<ops.size();++k) {
            if(s.pc!=entry(k)||s.gpr[3]!=(k<4?a:b))throw std::runtime_error("guest argument mismatch");
            const auto v=s.step();
            if(v.reason!=Stop::running||v.retired!=1||v.pc!=entry(k)||v.opcode!=words[k]||s.gpr[3]!=want[k]||s.floating_status()!=status[k])
                throw std::runtime_error("compiled conversion result/status mismatch");
            if(k<7) {
                const auto f=s.run(4);
                if(f.reason!=Stop::budget||f.retired!=4||s.pc!=entry(k+1)||s.floating_status()!=status[k])
                    throw std::runtime_error("guest return/call boundary mismatch");
                for(unsigned j=0;j<4;++j)if(s.local.read(out+16*k+4*j,4)!=want[k][j])throw std::runtime_error("stored result mismatch");
            }
        }
        const auto r=s.run(100);
        if(r.reason!=Stop::signal||r.detail!=0x2123||r.retired!=4||r.pc!=0x164||s.pc!=0x168||s.gpr[3]!=want[1]||
           s.gpr[1]!=base.gpr[1]||s.floating_status()!=status[7])throw std::runtime_error("guest completion mismatch");
        for(unsigned k=0;k<want.size();++k)for(unsigned j=0;j<4;++j)
            if(s.local.read(out+16*k+4*j,4)!=want[k][j])throw std::runtime_error("guest output mismatch");
        for(unsigned j=80;j<128;++j)if(s.gpr[j]!=base.gpr[j])throw std::runtime_error("callee saved register mismatch");
        for(unsigned j=0;j<4;++j)if(s.local.read(arg+4*j,4)!=a[j]||s.local.read(arg+16+4*j,4)!=b[j])throw std::runtime_error("input overwritten");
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
        constexpr U ints[]{0,1,2,3,0x7ffffe,0x7fffff,0x800000,0x800001,0xffffff,0x1000000,0x1000001,0x1000002,
            0x1000003,0x7ffffffdu,0x7ffffffeu,0x7fffffffu,0x80000000u,0x80000001u,0x800000feu,0xffffff00u,
            0xffffff01u,0xfffffffeu,0xffffffffu,0xdeadbeefu};
        constexpr U floats[]{0,0x80000000u,1,0x807fffffu,0x00800000u,0x80800000u,0x3f7fffffu,0x3f800000u,
            0x3fc00000u,0xbfc00000u,0x4effffffu,0x4f000000u,0x4f000001u,0xcf000000u,0xcf000001u,0x4f7fffffu,
            0x4f800000u,0x7f7fffffu,0x7f800000u,0xffffffffu};
        for(U a:ints)for(U b:floats)suite.check({a,0u-a,a+1u,~a},{b,b^0x80000000u,b+1u,b-1u});
        suite.check({1u,0xffffffffu,0x80000000u,0x01000001u},{0x4f000000u,0xcf000001u,0x7f800001u,0x3fc00000u});
        for(unsigned k=0;k<4096;++k){Q a{},b{};for(unsigned j=0;j<4;++j){a[j]=suite.random();b[j]=suite.random();}suite.check(a,b);}
        std::cout<<"SPU compiled convert: "<<suite.n<<" ELF runs, "<<suite.n*8<<" kernel calls, "<<suite.full_ls<<" full local-store comparisons\n";
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
