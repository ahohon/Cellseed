#include "cellseed/cpu.hpp"
#include "spu_fused_oracle.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
namespace {
using namespace cellseed;
using namespace fused_oracle;
using Q=Spu::Quad;
constexpr std::array<Op,5> ops{FA,FS,FMA,FMS,FNMS};
constexpr U opcode(Op op,U rt,U ra,U rb,U rc) {
    constexpr std::array<U,5> codes{0x58800000u,0x58a00000u,0xe0000000u,0xf0000000u,0xd0000000u};
    return op<FMA?codes[op]|(rb<<14)|(ra<<7)|rt:codes[op]|(rt<<21)|(rb<<14)|(ra<<7)|rc;
}
class Suite {
    Spu s;
    std::mt19937 rng{0x025beef2u};
public:
    unsigned n=0,add_count=0,fused_count=0;
    Suite(){s.local.write(0x1000,4,0xc0ffeeefu);for(auto& q:s.gpr)for(auto& v:q)v=random();}
    U random(){return static_cast<U>(rng());}
    void check(Op op,U rt,U ra,U rb,U rc,const std::array<Q,4>& vals,bool clear=false) {
        Q flags{((n%16u)<<8)|(random()%8),random()&0x3f07u,random()&0x3f07u,random()&0x0f07u};
        if(clear)for(auto& x:flags)x&=~7u;
        s.gpr[7]=flags;s.pc=4;s.local.write(4,4,0x77400380u);
        if(s.step().reason!=Stop::running||s.floating_status()!=flags)throw std::runtime_error("FPSCR seed failed");
        for(unsigned j=0;j<4;++j)s.gpr[3+j]=vals[j];
        auto want=s.gpr;auto status=flags;
        for(unsigned j=0;j<4;++j){const auto v=eval(op,s.gpr[ra][j],s.gpr[rb][j],s.gpr[rc][j]);want[rt][j]=v.bits;status[j]|=v.flags;}
        const U pc=(n%127==0?0x3fffcu:0u),w=opcode(op,rt,ra,rb,rc);
        s.pc=pc;s.local.write(pc,4,w);const auto r=s.step();
        if(r.reason!=Stop::running||r.retired!=1||r.pc!=pc||r.opcode!=w||s.pc!=(pc+4)%Spu::local_size||s.gpr!=want||
           s.floating_status()!=status||s.local.read(pc,4)!=w||s.local.read(0x1000,4)!=0xc0ffeeefu){
            std::cerr<<"SPU add/fused mismatch at vector "<<n<<" opcode="<<std::hex<<w<<'\n';throw std::runtime_error("SPU fused mismatch");
        }
        if(op<FMA)++add_count;else ++fused_count;++n;
    }
};
}
int main() {
    Suite t;
    constexpr U edge[]{0,1,0x7fffff,0x00800000u,0x00800001u,0x00ffffffu,0x3effffffu,0x3f000000u,
                       0x3f7fffffu,0x3f800000u,0x3f800001u,0x3f800002u,0x40000000u,0x7f7fffffu,
                       0x7f800000u,0x7f800001u,0x7fffffffu};
    for(U a:edge)for(U b:edge) {
        const std::array<Q,4> vals{Q{a,a|0x80000000u,a,a|0x80000000u},Q{b,b,b|0x80000000u,b|0x80000000u},
                                   Q{0x7fffffffu,0x80000001u,0x3f800000u,0x00800000u},Q{}};
        for(auto op:{FA,FS})for(U rt=3;rt<=5;++rt)for(U ra=3;ra<=5;++ra)for(U rb=3;rb<=5;++rb)
            t.check(op,rt,ra,rb,6,vals);
    }
    // Exact fused cancellation examples, all alias arrangements. The lane2
    // result must retain product low bits instead of a separately rounded FM.
    const std::array<Q,4> special{
        Q{0x3f800000u,0x7fffffffu,0x3f800001u,0x00800000u},
        Q{0x00800000u,0x40000000u,0x3f800001u,0x3f000000u},
        Q{0xbf800000u,0xffffffffu,0xbf800002u,0x00800000u},
        Q{0,0x80000001u,0x7fffffff,0xff800000u}};
    for(auto op:{FMA,FMS,FNMS})for(U rt=3;rt<=6;++rt)for(U ra=3;ra<=6;++ra)for(U rb=3;rb<=6;++rb)for(U rc=3;rc<=6;++rc)
        t.check(op,rt,ra,rb,rc,special,true);
    // 0xffffffff is a genuine FMS with all register fields 127. The old
    // generic unsupported-opcode sentinel must no longer reject this word.
    t.check(FMS,127,127,127,127,special,true);
    t.check(FMA,0,127,0,63,special,true);
    t.check(FNMS,63,0,127,63,special,true);
    // Full 256x256 exponent matrix for add/sub, all sign pairs and clear
    // single flags. Includes remote exponent subtraction and max+tiny.
    for(U ea=0;ea<256;++ea)for(U eb=0;eb<256;++eb) {
        const U a=(ea<<23)|(t.random()&0x7fffffu),b=(eb<<23)|(t.random()&0x7fffffu);
        const std::array<Q,4> vals{Q{a,a|0x80000000u,a,a|0x80000000u},Q{b,b,b|0x80000000u,b|0x80000000u},Q{},Q{}};
        for(auto op:{FA,FS})t.check(op,3+t.random()%3,3,4,6,vals,true);
    }
    // All product exponent bands against sixteen representative additional
    // exponents, random fractions/signs and independent RC values.
    constexpr std::array<U,16> bands{0,1,2,63,64,126,127,128,129,190,191,192,253,254,255,255};
    for(U ea=0;ea<256;++ea)for(U eb:bands) {
        std::array<Q,4> vals{};
        for(U j=0;j<4;++j) {
            vals[0][j]=(ea<<23)|(t.random()&0x807fffffu);
            vals[1][j]=(eb<<23)|(t.random()&0x807fffffu);
            vals[2][j]=t.random();
        }
        for(auto op:{FMA,FMS,FNMS})t.check(op,3+t.random()%4,3,4,5,vals,true);
    }
    for(unsigned k=0;k<4096;++k) {
        std::array<Q,4> vals{};for(auto& q:vals)for(auto& v:q)v=t.random();
        for(auto op:ops)t.check(op,3+t.random()%4,3+t.random()%4,3+t.random()%4,3+t.random()%4,vals);
    }
    std::cout<<"SPU fused: "<<t.n<<" four-lane vectors passed; "<<t.add_count<<" add/sub, "<<t.fused_count<<" fused\n";
}
