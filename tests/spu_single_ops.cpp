#include "cellseed/cpu.hpp"
#include "spu_single_oracle.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
enum Op { FCGT, FCMGT, FCEQ, FCMEQ, FM };
constexpr std::array<Op,5> ops{FCGT,FCMGT,FCEQ,FCMEQ,FM};
constexpr U opcode(Op op) {
    constexpr std::array<U,5> words{0x58400000u,0x59400000u,0x78400000u,0x79400000u,0x58c00000u};
    return words[op];
}
single_oracle::Result expected(Op op,U a,U b) {
    const double x=single_oracle::value(a),y=single_oracle::value(b);
    if(op==FM)return single_oracle::multiply(a,b);
    bool ok=false;
    switch(op) {
    case FCGT: ok=x>y;break;
    case FCMGT: ok=std::abs(x)>std::abs(y);break;
    case FCEQ: ok=x==y;break;
    case FCMEQ: ok=std::abs(x)==std::abs(y);break;
    case FM: break;
    }
    return {ok?0xffffffffu:0u,0};
}
class Suite {
    Spu s;
    std::mt19937 rng{0x024abc16u};
public:
    unsigned n=0,fm_count=0,cmp_count=0;
    Suite() {
        s.local.write(0x1000,4,0xc0ffeeefu);
        for(auto& q:s.gpr)for(auto& x:q)x=random();
    }
    U random() {return static_cast<U>(rng());}
    void check(Op op,U rt,U ra,U rb,const std::array<Q,3>& vals,bool clear_single=false) {
        // Every rounding mode pair, plus varying sticky flags including no
        // preexisting single-precision flags. These never control SP arithmetic.
        Q flags{((n%16u)<<8)|(random()%8),random()&0x3f07u,random()&0x3f07u,random()&0x0f07u};
        if(clear_single)for(auto& x:flags)x&=~7u;
        s.gpr[7]=flags;s.pc=4;s.local.write(4,4,0x77400380u);
        if(s.step().reason!=Stop::running||s.floating_status()!=flags)throw std::runtime_error("FPSCR seed failed");
        for(unsigned j=0;j<3;++j)s.gpr[3+j]=vals[j];
        auto want=s.gpr;auto status=flags;
        for(unsigned j=0;j<4;++j) {
            const auto v=expected(op,s.gpr[ra][j],s.gpr[rb][j]);
            want[rt][j]=v.bits;status[j]|=v.flags;
        }
        const unsigned pc=(n%127==0 ? 0x3fffcu : 0u);
        const unsigned w=opcode(op)|(rb<<14)|(ra<<7)|rt;
        s.pc=pc;s.local.write(pc,4,w);
        const auto r=s.step();
        if(r.reason!=Stop::running||r.retired!=1||r.pc!=pc||r.opcode!=w||s.pc!=(pc+4)%Spu::local_size||
           s.gpr!=want||s.floating_status()!=status||s.local.read(pc,4)!=w||s.local.read(0x1000,4)!=0xc0ffeeefu) {
            std::cerr<<"SPU single precision mismatch op="<<op<<" case="<<n<<" opcode="<<std::hex<<w<<'\n';
            throw std::runtime_error("SPU single precision mismatch");
        }
        if(op==FM)++fm_count;else ++cmp_count;
        ++n;
    }
    void unsupported() {
        // Double multiply and double fused operations remain out of scope.
        for(unsigned w:{0x59c14203u,0x6b814203u,0x6ba14203u}) {
            s.pc=0;s.local.write(0,4,w);
            auto old=s.gpr;const auto flags=s.floating_status();const auto r=s.step();
            if(r.reason!=Stop::unsupported||r.retired||r.pc||r.opcode!=w||s.pc||s.gpr!=old||s.floating_status()!=flags)
                throw std::runtime_error("unsupported arithmetic opcode accepted");
        }
    }
};
}
int main() {
    Suite t;
    constexpr U edge[]{0,1,0x007ffffe,0x007fffff,0x00800000,0x00800001,0x00ffffff,
                        0x3effffff,0x3f000000,0x3f000001,0x3f7fffff,0x3f800000,0x3f800001,
                        0x40000000,0x7f7ffffe,0x7f7fffff,0x7f800000,0x7f800001,0x7fc00000,0x7ffffffe,0x7fffffff};
    // Every selected edge pair with every RA/RB/RT alias arrangement. Two
    // sources carry all four sign pairs between them, including both zeros.
    for(U a:edge)for(U b:edge) {
        const std::array<Q,3> v{Q{a,a|0x80000000u,a,a|0x80000000u},Q{b,b,b|0x80000000u,b|0x80000000u},
                                Q{0x7fffffffu,0x00000001u,0x3f800000u,0x00800000u}};
        for(auto op:ops)for(U rt=3;rt<=5;++rt)for(U ra=3;ra<=5;++ra)for(U rb=3;rb<=5;++rb)
            t.check(op,rt,ra,rb,v);
    }
    // All 65,536 exponent pairs plus random fractions and mixed signs. This
    // includes exponent zero and 255 and normalization/overflow/underflow transitions.
    for(U ea=0;ea<256;++ea)for(U eb=0;eb<256;++eb) {
        const U a=(ea<<23)|(t.random()&0x7fffffu),b=(eb<<23)|(t.random()&0x7fffffu);
        const std::array<Q,3> v{Q{a,a|0x80000000u,a,a|0x80000000u},Q{b,b,b|0x80000000u,b|0x80000000u},Q{}};
        for(auto op:ops)t.check(op,3+t.random()%3,3,4,v,true);
    }
    for(unsigned k=0;k<8192;++k) {
        std::array<Q,3> v{};
        for(auto& q:v) for(auto& x:q)x=t.random();
        for(auto op:ops)t.check(op,3+t.random()%3,3+t.random()%3,3+t.random()%3,v);
    }
    t.unsupported();
    std::cout<<"SPU single: "<<t.n<<" four-lane vectors passed; "<<t.cmp_count<<" compare, "<<t.fm_count<<" multiply; 3 unsupported rejected\n";
}
