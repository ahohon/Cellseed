#include "cellseed/spu_elf.hpp"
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
constexpr unsigned arg=0x3000,out=0x3030,out_end=0x3090;
std::int64_t signed16(U v) {
    const auto lo=static_cast<std::int64_t>(v%65536u);
    return lo>=32768 ? lo-65536 : lo;
}
class Suite {
    Spu base;
    std::vector<std::uint32_t> initial;
    std::mt19937 rng{0x023abc16u};
public:
    unsigned n=0, full_ls=0;
    explicit Suite(const std::vector<std::uint8_t>& elf): initial(Spu::local_size/4) {
        std::vector<std::uint8_t> bg(Spu::local_size);
        for(auto& c:bg)c=static_cast<std::uint8_t>(rng());
        base.local.copy(0,bg);
        const auto e=load_spu_elf(elf,base.local);
        if(!e||e.entry!=0x100)throw std::runtime_error("unexpected guest ELF");
        base.pc=e.entry;
        for(unsigned j=0;j<128;++j) for(auto& x:base.gpr[j])x=random();
        base.gpr[1]={0x3e000,0,0,0};
        for(unsigned k=0;k<initial.size();++k)initial[k]=static_cast<U>(base.local.read(4*k,4));
    }
    U random() { return static_cast<U>(rng()); }
    void check(const Q& a,const Q& b,const Q& c) {
        Spu s=base;
        const std::array<Q,3> inputs{a,b,c};
        std::array<Q,6> want{};
        for(unsigned j=0;j<4;++j) {
            for(unsigned k=0;k<inputs.size();++k)s.local.write(arg+16*k+4*j,4,inputs[k][j]);
            // Full 32-bit multiplication is checked by one widened multiply,
            // not by the three halfword partial products used by GCC's output.
            want[0][j]=static_cast<U>(std::uint64_t{a[j]}*b[j]);
            want[1][j]=(a[j]%65536u)*(b[j]%65536u);
            want[2][j]=static_cast<U>(signed16(a[j])*signed16(b[j]));
            want[3][j]=static_cast<U>(signed16(a[j])*(-157));
            want[4][j]=(a[j]%65536u)*65025u;
            want[5][j]=static_cast<U>(signed16(a[j])*signed16(b[j])+c[j]);
        }
        const auto r=s.run(100);
        if(r.reason!=Stop::signal||r.detail!=0x2123||r.retired!=41||r.pc!=0x160||
           s.pc!=0x164||s.gpr[3]!=want[0]||s.gpr[1]!=base.gpr[1]||
           s.floating_status()!=base.floating_status())throw std::runtime_error("guest completion mismatch");
        // ABI does not specify the upper slots of scalar C returns (kernels 1..3).
        for(unsigned k=0;k<want.size();++k)for(unsigned j=0;j<4;++j) {
            if(k>=1&&k<=3&&j!=0)continue;
            if(s.local.read(out+16*k+4*j,4)!=want[k][j])throw std::runtime_error("guest output mismatch");
        }
        for(unsigned j=80;j<128;++j)if(s.gpr[j]!=base.gpr[j])throw std::runtime_error("callee saved register mismatch");
        for(unsigned j=0;j<3;++j)for(unsigned k=0;k<4;++k)
            if(s.local.read(arg+16*j+4*k,4)!=inputs[j][k])throw std::runtime_error("input overwritten");
        if(s.local.read(arg-4,4)!=initial[arg/4-1]||s.local.read(out_end,4)!=initial[out_end/4])
            throw std::runtime_error("guard overwritten");
        // Representative full-memory comparisons without pretending scalar unused slots are ABI outputs.
        if(n%32==0) {
            for(unsigned i=0;i<initial.size();++i) {
                const unsigned addr=4*i;
                if(addr>=arg&&addr<out_end)continue;
                if(s.local.read(addr,4)!=initial[i])throw std::runtime_error("LS modified outside allowed data");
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
    if(!input) return 2;
    const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
    try {
        Suite suite(bytes);
        constexpr U edges[]{0,1,2,0x7ffe,0x7fff,0x8000,0x8001,0xfffe,0xffff,0x10000,
                            0x7fffffffu,0x80000000u,0x80000001u,0xffff0000u,0xffffffffu};
        for(U x:edges)for(U y:edges)suite.check({x,y,~x,~y},{y,x,x^0x80000000u,y^0x8000u},
                                               {0xffffffffu,0x80000000u,0x7fffffffu,x});
        for(unsigned i=0;i<4096;++i) {
            Q a{},b{},c{};
            for(unsigned j=0;j<4;++j){a[j]=suite.random();b[j]=suite.random();c[j]=suite.random();}
            suite.check(a,b,c);
        }
        std::cout<<"SPU compiled multiply: "<<suite.n<<" ELF runs, "<<suite.n*6
                 <<" kernel calls, "<<suite.full_ls<<" full local-store comparisons\n";
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
