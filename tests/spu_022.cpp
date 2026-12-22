#include "cellseed/cpu.hpp"
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>
#include <utility>

namespace {
using namespace cellseed;
using Q=Spu::Quad;
using U=std::uint64_t;
constexpr U sign=U{1}<<63, unit=U{1}<<52, largest=0x7fefffffffffffffull;
constexpr U one=0x3ff0000000000000ull, half=0x3c90000000000000ull;
constexpr Q pair(U a,U b) {
    return {static_cast<unsigned>(a>>32),static_cast<unsigned>(a),
            static_cast<unsigned>(b>>32),static_cast<unsigned>(b)};
}
Result step(Spu& s,unsigned op) {
    s.pc=0;
    s.local.write(0,4,op);
    return s.step();
}

// Independent test oracle. Requires ordinary IEEE binary64 with gradual
// underflow, default nearest rounding, and no fast-math reassociation.
struct Lane { U bits; unsigned flags; };
Lane oracle(U a,U b) {
    static_assert(std::numeric_limits<double>::is_iec559);
    double x=std::bit_cast<double>(a),y=-std::bit_cast<double>(b);
    if (std::abs(y)>std::abs(x)) std::swap(x,y);
    const double z=x+y;
    const auto bits=std::bit_cast<U>(z);
    if (std::isinf(z)) return {bits,0x2800u};
    // FastTwoSum with the larger magnitude first.
    return {bits,y!=(z-x) ? 0x800u : 0u};
}

bool check(Spu& s,U a,U b,U c,U d,unsigned n,bool ok=true,unsigned mode=0) {
    const auto rt=3+n%3; // distinct, alias RA, alias RB
    const auto rb=(n%4==0 && a==b && c==d) ? 4u : 5u;
    const Q initial{(mode<<8)|5u,0x403u,0x101u,0x601u};
    s.gpr[7]=initial;
    if (step(s,0x77400380).reason!=Stop::running) return false; // fscrwr r7
    s.gpr[3]={13,12,11,10};
    s.gpr[4]=pair(a,c);
    s.gpr[5]=pair(b,d);
    auto expected=s.gpr;
    auto status=initial;
    if (ok) {
        const auto first=oracle(a,b),second=oracle(c,d);
        expected[rt]=pair(first.bits,second.bits);
        status[1]|=first.flags;
        status[2]|=second.flags;
    }
    const unsigned op=0x59a00000u|(rb<<14)|(4u<<7)|rt;
    const auto r=step(s,op);
    if (r.reason!=(ok ? Stop::running : Stop::unsupported) || r.retired!=ok ||
        s.pc!=(ok ? 4u : 0u) || r.pc || r.opcode!=op || s.gpr!=expected ||
        s.floating_status()!=status) {
        std::cerr<<"SPU DFS mismatch at case "<<n<<std::hex<<" operands "
                 <<a<<" "<<b<<" "<<c<<" "<<d<<" op "<<op<<" mode "<<mode<<"\n";
        return false;
    }
    return true;
}
} // namespace

int main() {
    cellseed::Spu s;
    unsigned n=0;
    constexpr U edges[]={0,sign,unit,unit+1,unit*2-1,unit*2,one-1,one,one+1,
                         one+2,half-1,half,half+1,half+unit,largest-1,largest};
    for (U a:edges) for (U b:edges) for (U x:{U{0},sign}) for (U y:{U{0},sign}) {
        if (!check(s,a^x,b^y,b^y,a^x,n++)) return 1;
    }
    std::mt19937_64 random(0x5eed022);
    for (unsigned e=1;e<=2046;++e) {
        const U power=U{e}<<52;
        for (unsigned i=0;i<16;++i) {
            const auto v=[&](U exp) {return exp|(random()&(sign|(unit-1)));};
            const U a=v(power), b=v(U{1+random()%2046}<<52);
            const U c=v(power),d=v(power);
            if (!check(s,a,b,c,d,n++)) return 1;
            const U near=power>unit ? power-1-i : power+i;
            if (!check(s,power,unit+i,power^sign,near^sign,n++)) return 1;
        }
    }
    for (unsigned mode=1;mode<=15;++mode)
        if (!check(s,one,unit,largest,largest^sign,n++,false,mode)) return 1;
    constexpr U invalid[]={1,unit-1,largest+1,largest+2,0x7ff8000000000000ull};
    for (U v:invalid) for (U x:{v,v|sign}) {
        if (!check(s,x,one,largest,largest^sign,n++,false) ||
            !check(s,one,x,one,unit,n++,false) ||
            !check(s,largest,largest^sign,x,one,n++,false) ||
            !check(s,one,unit,one,x,n++,false)) return 1;
    }
    std::cout<<"SPU DFS: "<<n<<" two-lane instruction vectors passed\n";
}
