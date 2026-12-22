#include "cellseed/spu_elf.hpp"
#include "spu_single_oracle.hpp"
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
using U=std::uint32_t;
using Q=Spu::Quad;
constexpr unsigned arg=0x3000,out=0x3020,out_end=0x3080;
class Suite {
    Spu base;
    std::vector<U> initial;
    std::mt19937 rng{0x024abc16u};
public:
    unsigned n=0,full_ls=0;
    explicit Suite(const std::vector<std::uint8_t>& elf): initial(Spu::local_size/4) {
        std::vector<std::uint8_t> bg(Spu::local_size);
        for(auto& c:bg)c=static_cast<std::uint8_t>(rng());
        base.local.copy(0,bg);const auto e=load_spu_elf(elf,base.local);
        if(!e||e.entry!=0x100)throw std::runtime_error("unexpected guest ELF");
        base.pc=e.entry;
        for(auto& q:base.gpr) for(auto& x:q)x=random();
        base.gpr[1]={0x3e000,0,0,0};
        for(unsigned k=0;k<initial.size();++k)initial[k]=static_cast<U>(base.local.read(4*k,4));
    }
    U random() {return static_cast<U>(rng());}
    void check(const Q& a,const Q& b) {
        Spu s=base;
        // Initialize status with the actual FSCRWR, then restore scratch and
        // register contents before executing the untouched linked code.
        const Q flags{((n%16u)<<8)|(random()%8),random()&0x3f07u,random()&0x3f07u,random()&0x0f07u};
        constexpr U scratch=0x3eff0u;
        const auto old=s.gpr[7];s.gpr[7]=flags;s.pc=scratch;s.local.write(scratch,4,0x77400380u);
        if(s.step().reason!=Stop::running||s.floating_status()!=flags)throw std::runtime_error("FPSCR setup mismatch");
        s.gpr[7]=old;s.pc=base.pc;s.local.write(scratch,4,initial[scratch/4]);
        auto status=flags;
        std::array<Q,6> want{};
        for(unsigned j=0;j<4;++j) {
            s.local.write(arg+4*j,4,a[j]);s.local.write(arg+16+4*j,4,b[j]);
            const double x=single_oracle::value(a[j]),y=single_oracle::value(b[j]);
            want[0][j]=x>y?a[j]:b[j]; // SELB retains original raw bits, even for zero-like values
            want[1][j]=x==y?0xffffffffu:0u;
            want[2][j]=std::abs(x)==std::abs(y)?0xffffffffu:0u;
            want[3][j]=x>y?0xffffffffu:0u;
            want[4][j]=std::abs(x)>std::abs(y)?0xffffffffu:0u;
            const auto v=single_oracle::multiply(a[j],b[j]);want[5][j]=v.bits;status[j]|=v.flags;
        }
        // First five compiler-generated kernels and the final call's BRSL
        // retire before FM. None of the compare/selection steps can set status.
        const auto pre=s.run(35);
        if(pre.reason!=Stop::budget||pre.retired!=35||pre.pc!=0x1a0||s.pc!=0x1a0||s.floating_status()!=flags)
            throw std::runtime_error("guest compare prefix mismatch");
        for(unsigned k=0;k<5;++k)for(unsigned j=0;j<4;++j)
            if(s.local.read(out+16*k+4*j,4)!=want[k][j])throw std::runtime_error("guest compare result mismatch");
        for(unsigned j=0;j<4;++j)if(s.local.read(out+80+4*j,4)!=0x55555555u)throw std::runtime_error("premature multiply result");
        const auto r=s.run(100);
        if(r.reason!=Stop::signal||r.detail!=0x2123||r.retired!=5||r.pc!=0x164||s.pc!=0x168||
           s.gpr[3]!=want[0]||s.gpr[1]!=base.gpr[1]||s.floating_status()!=status)
            throw std::runtime_error("guest completion mismatch");
        for(unsigned k=0;k<want.size();++k)for(unsigned j=0;j<4;++j)
            if(s.local.read(out+16*k+4*j,4)!=want[k][j])throw std::runtime_error("guest output mismatch");
        for(unsigned j=80;j<128;++j)if(s.gpr[j]!=base.gpr[j])throw std::runtime_error("callee saved register mismatch");
        for(unsigned j=0;j<4;++j)if(s.local.read(arg+4*j,4)!=a[j]||s.local.read(arg+16+4*j,4)!=b[j])
            throw std::runtime_error("input overwritten");
        if(s.local.read(arg-4,4)!=initial[arg/4-1]||s.local.read(out_end,4)!=initial[out_end/4])
            throw std::runtime_error("guard overwritten");
        if(n%32==0) {
            for(unsigned k=0;k<initial.size();++k) {
                const unsigned addr=4*k;if(addr>=arg&&addr<out_end)continue;
                if(s.local.read(addr,4)!=initial[k])throw std::runtime_error("LS modified outside allowed data");
            }
            ++full_ls;
        }
        ++n;
    }
};
}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    std::ifstream input(argv[1],std::ios::binary);
    if(!input)return 2;
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
    try {
        Suite suite(bytes);
        constexpr U edge[]{0,1,0x007ffffe,0x007fffff,0x00800000,0x00800001,0x00ffffff,
                            0x3effffff,0x3f000000,0x3f000001,0x3f7fffff,0x3f800000,0x3f800001,
                            0x40000000,0x7f7ffffe,0x7f7fffff,0x7f800000,0x7f800001,0x7fc00000,0x7ffffffe,0x7fffffff};
        for(U a:edge)for(U b:edge)suite.check({a,a|0x80000000u,a,a|0x80000000u},{b,b,b|0x80000000u,b|0x80000000u});
        for(unsigned e=0;e<256;++e) {
            const auto a=(e<<23)|(suite.random()&0x7ffffeu),b=a+1u;
            suite.check({a,a|0x80000000u,a,a|0x80000000u},{a,b|0x80000000u,b,a});
        }
        for(unsigned i=0;i<4096;++i) {
            Q a{},b{};for(unsigned j=0;j<4;++j){a[j]=suite.random();b[j]=suite.random();}
            suite.check(a,b);
        }
        std::cout<<"SPU compiled single: "<<suite.n<<" ELF runs, "<<suite.n*6
                 <<" kernel calls, "<<suite.full_ls<<" full local-store comparisons\n";
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
