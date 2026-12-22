#include "cellseed/cpu.hpp"
#include "spu_convert_oracle.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
using namespace cellseed;
using namespace convert_oracle;
using Q=Spu::Quad;
constexpr std::array<Op,4> ops{CSFLT,CUFLT,CFLTS,CFLTU};
constexpr U opcode(Op op,U rt,U ra,U i8) {
    constexpr std::array<U,4> codes{0x76800000u,0x76c00000u,0x76000000u,0x76400000u};
    return codes[op]|(i8<<14)|(ra<<7)|rt;
}
constexpr unsigned bias(Op op){return op==CSFLT||op==CUFLT?155u:173u;}
class Suite {
    Spu s;
    std::mt19937 rng{0x027ca57u};
public:
    unsigned n=0,invalid=0;
    Suite(){s.local.write(0x1000,4,0xc0ffeeefu);for(auto& q:s.gpr)for(auto& x:q)x=random();}
    U random(){return static_cast<U>(rng());}
    void check(Op op,U rt,U ra,U i8,Q input,bool clear=false) {
        Q flags{((n%16u)<<8)|(random()%8),random()&0x3f07u,random()&0x3f07u,random()&0x0f07u};
        if(clear)for(auto& x:flags)x&=~7u;
        s.gpr[7]=flags;s.pc=4;s.local.write(4,4,0x77400380u);
        if(s.step().reason!=Stop::running||s.floating_status()!=flags)throw std::runtime_error("FPSCR seed failed");
        s.gpr[ra]=input;
        const bool ok=i8<=bias(op)&&bias(op)-i8<=127u;
        auto want=s.gpr;auto status=flags;
        if(ok)for(unsigned j=0;j<4;++j){const auto r=eval(op,input[j],bias(op)-i8);want[rt][j]=r.bits;status[j]|=r.flags;}
        const U pc=(n%127==0?0x3fffcu:0u),w=opcode(op,rt,ra,i8);
        s.pc=pc;s.local.write(pc,4,w);const auto r=s.step();
        if(r.reason!=(ok?Stop::running:Stop::unsupported)||r.retired!=static_cast<unsigned>(ok)||r.pc!=pc||r.opcode!=w||
           s.pc!=(ok?(pc+4)%Spu::local_size:pc)||s.gpr!=want||s.floating_status()!=status||
           s.local.read(pc,4)!=w||s.local.read(0x1000,4)!=0xc0ffeeefu) {
            std::cerr<<"SPU conversion mismatch op="<<op<<" I8="<<i8<<" n="<<n<<" opcode="<<std::hex<<w<<'\n';
            throw std::runtime_error("SPU conversion mismatch");
        }
        ++n;if(!ok)++invalid;
    }
};
}
int main() {
    Suite t;
    // All raw I8 encodings with distinct/aliased targets, so both defined
    // immediate boundaries and every architecturally undefined scale are checked.
    for(auto op:ops)for(U i=0;i<256;++i) {
        t.check(op,3,4,i,{1,0xffffffffu,0x80000000u,0x7fffffffu},true);
        t.check(op,127,127,i,{0,0x7f800001u,0x80000001u,0x3fc00000u},true);
    }
    constexpr std::array<U,24> integers{0,1,2,3,0x7ffffe,0x7fffff,0x800000,0x800001,
        0xffffff,0x1000000,0x1000001,0x1000002,0x1000003,0x7ffffffdu,0x7ffffffeu,0x7fffffffu,
        0x80000000u,0x80000001u,0x800000feu,0xffffff00u,0xffffff01u,0xfffffffeu,0xffffffffu,0xdeadbeefu};
    for(U sc=0;sc<128;++sc)for(auto op:{CSFLT,CUFLT}) {
        for(unsigned j=0;j<integers.size();j+=4){
            const Q x{integers[j],integers[j+1],integers[j+2],integers[j+3]};
            t.check(op,3,4,bias(op)-sc,x,true);t.check(op,4,4,bias(op)-sc,x);
        }
        for(unsigned bit=0;bit<32;++bit) {
            const U a=1u<<bit;Q x{a,a-1,a+1,0u-a};
            t.check(op,0,127,bias(op)-sc,x,true);
        }
    }
    // Every exponent/scale pair for both float->int forms, with zero and
    // maximal exponent special encodings, sign, fractions and saturation edges.
    for(U e=0;e<256;++e)for(U sc=0;sc<128;++sc)for(auto op:{CFLTS,CFLTU}) {
        const U base=e<<23;
        t.check(op,3,4,bias(op)-sc,{base,base|0x7fffffu,base|0x80000000u,base|0x80000000u|(t.random()&0x7fffffu)},true);
    }
    constexpr std::array<U,20> floats{0,0x80000000u,1,0x807fffffu,0x00800000u,0x80800000u,
          0x3f7fffffu,0x3f800000u,0x3fc00000u,0xbfc00000u,0x4effffffu,0x4f000000u,0x4f000001u,0xcf000000u,0xcf000001u,
          0x4f7fffffu,0x4f800000u,0x7f7fffffu,0x7f800000u,0xffffffffu};
    for(U sc=0;sc<128;++sc)for(auto op:{CFLTS,CFLTU})for(unsigned j=0;j<floats.size();j+=4){
        Q x{floats[j],floats[j+1],floats[j+2],floats[j+3]};t.check(op,4,4,bias(op)-sc,x);
    }
    for(unsigned k=0;k<8192;++k)for(auto op:ops) {
        const U sc=t.random()%128u;const Q x{t.random(),t.random(),t.random(),t.random()};
        t.check(op,3+t.random()%3,3+t.random()%3,bias(op)-sc,x);
    }
    std::cout<<"SPU convert: "<<t.n-t.invalid<<" valid four-lane vectors passed; "<<t.invalid<<" undefined-scale instructions rejected atomically\n";
}
