#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
enum Op { MPY, MPYU, MPYH, MPYI, MPYUI, MPYA };
// Test oracle uses signed widened arithmetic and division/remainder, not
// the core's modular sign-extension or shift/mask implementation.
std::int64_t signed16(U v) {
    const auto lo=static_cast<std::int64_t>(v%65536u);
    return lo>=32768 ? lo-65536 : lo;
}
std::int64_t imm10(U n) { return n>=512 ? static_cast<std::int64_t>(n)-1024 : n; }
U expected(Op op,U a,U b,U c,U imm) {
    const auto k=imm10(imm);
    switch(op) {
    case MPY: return static_cast<U>(signed16(a)*signed16(b));
    case MPYU: return (a%65536u)*(b%65536u);
    case MPYH: return static_cast<U>(signed16(a/65536u)*signed16(b)*65536);
    case MPYI: return static_cast<U>(signed16(a)*k);
    case MPYUI: return static_cast<U>(std::uint64_t{a%65536u}*static_cast<std::uint16_t>(k));
    case MPYA: return static_cast<U>(signed16(a)*signed16(b)+c);
    }
    throw std::runtime_error("unknown test operation");
}
U encode(Op op,U rt,U ra,U rb,U rc,U i) {
    const auto rr=(rb<<14)|(ra<<7)|rt;
    switch(op) {
    case MPY: return 0x78800000u|rr;
    case MPYU: return 0x79800000u|rr;
    case MPYH: return 0x78a00000u|rr;
    case MPYI: return 0x74000000u|(i<<14)|(ra<<7)|rt;
    case MPYUI: return 0x75000000u|(i<<14)|(ra<<7)|rt;
    case MPYA: return 0xc0000000u|(rt<<21)|(rb<<14)|(ra<<7)|rc;
    }
    throw std::runtime_error("unknown test opcode");
}
class Suite {
    Spu s;
    std::mt19937 rng{0x023abc16u};
    const Q flags{0x0f07u,0x3f07u,0x2305u,0x0906u};
public:
    unsigned n=0;
    Suite() {
        s.gpr[7]=flags;
        s.local.write(0,4,0x77400380u); // FSCRWR r7
        if(s.step().reason!=Stop::running || s.floating_status()!=flags)
            throw std::runtime_error("could not seed FPSCR");
        s.local.write(0x1000,4,0x5a5a55aau);
        for (auto& q:s.gpr) for(auto& x:q) x=random();
    }
    U random() { return static_cast<U>(rng()); }
    void check(Op op,U rt,U ra,U rb,U rc,U imm,const std::array<Q,4>& regs) {
        for(unsigned j=0;j<4;++j) s.gpr[3+j]=regs[j];
        auto want=s.gpr;
        for(unsigned lane=0;lane<4;++lane)
            want[rt][lane]=expected(op,s.gpr[ra][lane],s.gpr[rb][lane],s.gpr[rc][lane],imm);
        const auto opcode=encode(op,rt,ra,rb,rc,imm);
        const U pc=(n%127==0 ? 0x3fffcu : 0u);
        s.pc=pc; s.local.write(pc,4,opcode);
        const auto r=s.step();
        if(r.reason!=Stop::running||r.retired!=1||r.pc!=pc||r.opcode!=opcode||
           s.pc!=(pc+4)%Spu::local_size||s.gpr!=want||s.floating_status()!=flags||
           s.local.read(0x1000,4)!=0x5a5a55aau||s.local.read(pc,4)!=opcode) {
            std::cerr<<"multiply operation "<<op<<" case "<<n<<" opcode "<<std::hex<<opcode<<'\n';
            throw std::runtime_error("SPU multiply mismatch");
        }
        ++n;
    }
    void invalid() {
        // Neighboring unsupported encodings still must not fall through to multiply.
        // 0x3c7 MPYS, 0x3c6 MPYHH and 0x3ce MPYHHU are verified separately.
        for(U w:{0x79010183u,0x79210183u,0x79610183u}) {
            const auto before=s.gpr;s.pc=0;s.local.write(0,4,w);
            const auto r=s.step();
            if(r.reason!=Stop::unsupported||r.retired||r.pc||r.opcode!=w||s.pc||
               s.gpr!=before||s.floating_status()!=flags)
                throw std::runtime_error("adjacent unsupported opcode accepted");
        }
    }
};
}
int main() {
    Suite test;
    constexpr std::array<U,12> edges{0,1,2,0x7ffe,0x7fff,0x8000,0x8001,0xfffe,0xffff,0x10000,0x80000000u,0xffffffffu};
    std::array<Q,4> regs{};
    // All alias placements for register forms, with adversarial sign boundaries.
    for(U x:edges) for(U y:edges) {
        regs={Q{x,y,x^0x8000u,~y},Q{~x,y^0x80000000u,y,x},
              Q{y,x,0x7fffffff,0xffffffff},Q{0x80000000u,~x,1,y}};
        for(U rt=3;rt<=6;++rt) for(U ra=3;ra<=6;++ra) for(U rb=3;rb<=6;++rb) {
            for(Op op:{MPY,MPYU,MPYH}) test.check(op,rt,ra,rb,3,0,regs);
            for(U rc=3;rc<=6;++rc) test.check(MPYA,rt,ra,rb,rc,0,regs);
        }
    }
    // Every immediate encoding (including sign-extension cases 0x200..0x3ff).
    for(U i=0;i<1024;++i) {
        for(auto& q:regs) for(auto& x:q)x=test.random();
        regs[0]={0xffffu,0xffff8000u,0x80017fffu,0x7fff0000u};
        for(U rt=3;rt<=6;++rt)for(U ra=3;ra<=6;++ra)
            for(Op op:{MPYI,MPYUI})test.check(op,rt,ra,3,3,i,regs);
    }
    // Random values and arbitrary aliasing for all six forms.
    for(unsigned iteration=0;iteration<4096;++iteration) {
        for(auto& q:regs)for(auto& x:q)x=test.random();
        for(Op op:{MPY,MPYU,MPYH,MPYI,MPYUI,MPYA})
            test.check(op,3+test.random()%4,3+test.random()%4,3+test.random()%4,
                       3+test.random()%4,test.random()%1024,regs);
    }
    test.invalid();
    std::cout<<"SPU multiply: "<<test.n<<" four-lane vectors passed; 3 adjacent opcodes rejected\n";
}
