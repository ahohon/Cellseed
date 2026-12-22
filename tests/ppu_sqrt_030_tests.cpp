#include "cellseed/cpu.hpp"
#include <bit>
#include <cmath>
#include <cfenv>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

namespace {
using namespace cellseed;
using U=std::uint64_t;
struct Format{
    unsigned fraction,bias,exp;
    constexpr U sign() const{return U{1}<<(fraction+exp);}
    constexpr U hidden() const{return U{1}<<fraction;}
    constexpr U inf() const{return sign()-hidden();}
};
constexpr Format f32{23,127,8}, f64{52,1023,11};
constexpr unsigned FX=0x80000000u,VX=0x20000000u,XX=0x02000000u,VXSNAN=0x01000000u,VXSQRT=0x200u;
std::size_t cases=0;
constexpr U raw32[]={0,0x80000000u,1,2,3,4,0x80000001u,0x007fffffu,0x00800000u,0x00800001u,0x80800000u,
    0x3f7fffffu,0x3f800000u,0x3f800001u,0x3f800002u,0x3f800003u,0x3fc00000u,
    0x40000000u,0x40400000u,0x407fffffu,0x40800000u,0x40800001u,0x41100000u,0x3f000000u,0x3e800000u,
    0xbf800000u,0xc0800000u,0x7f7fffffu,0xff7fffffu,0x7f800000u,0xff800000u,
    0x7fc00000u,0xffc01234u,0x7f800001u,0xff800001u,0x7fbfffffu};
constexpr U raw64[]={0,0x8000000000000000ull,1,2,3,4,0x8000000000000001ull,0x000fffffffffffffull,
    0x0010000000000000ull,0x0010000000000001ull,0x8010000000000000ull,
    0x3fefffffffffffffull,0x3ff0000000000000ull,0x3ff0000000000001ull,0x3ff0000000000002ull,0x3ff0000000000003ull,
    0x3ff8000000000000ull,0x4000000000000000ull,0x4008000000000000ull,0x400fffffffffffffull,
    0x4010000000000000ull,0x4010000000000001ull,0x4022000000000000ull,0x3fe0000000000000ull,0x3fd0000000000000ull,
    0xbff0000000000000ull,0xc010000000000000ull,0x7fefffffffffffffull,0xffefffffffffffffull,
    0x7ff0000000000000ull,0xfff0000000000000ull,0x7ff8000000000000ull,0xfff812345678abcdull,
    0x7ff0000000000001ull,0xfff0000000000001ull,0x7ff7ffffffffffffull};
U promote(unsigned w){
    if((w&0x7fffffffu)>0x7f800000u)return (U{w>>31}<<63)|0x7ff0000000000000ull|(U{w&0x7fffffu}<<29);
    return std::bit_cast<U>(static_cast<double>(std::bit_cast<float>(w)));
}
constexpr unsigned enc(unsigned op,unsigned rt,unsigned ra,unsigned rb,unsigned xo,bool rc=false){return op<<26|rt<<21|ra<<16|rb<<11|xo<<1|unsigned(rc);}
Ppu initial(unsigned flags){
    Ppu p;p.lr=0x1234;p.ctr=0x5678;p.xer=0xe000007fu;p.cr=0x12345678;p.fpscr=flags;p.vscr=0x10001u;
    for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234000000000000ull+i;p.fpr[i]=0xabcdaaaaa0000000ull+i;
        for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<std::uint8_t>(i*31+j*19);}
    return p;
}
bool same(const Ppu& a,const Ppu& b){return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.fpscr==b.fpscr&&a.cr==b.cr&&a.xer==b.xer&&a.lr==b.lr&&a.ctr==b.ctr&&a.pc==b.pc;}
void run(Ppu p,Ppu expected,unsigned op,Stop reason=Stop::running){
    Memory mem(8);mem.write(0,4,op);mem.write(4,4,0xdeadbeefu);
    if(reason==Stop::running)expected.pc=4;
    for(bool single:{false,true}){
        auto c=p;auto m=mem;const auto r=single?c.step(m):c.run(m,1);
        const auto stop=(!single&&reason==Stop::running)?Stop::budget:reason;
        if(r.reason!=stop||r.retired!=unsigned(reason==Stop::running)||r.pc!=(stop==Stop::budget?4u:0u)||r.opcode!=(stop==Stop::budget?0u:op)||!same(c,expected)){
            const auto rt=(op>>21)&31u;
            std::cerr<<std::hex<<"word "<<op<<" input "<<p.fpr[5]<<" fpr "<<c.fpr[rt]<<" expected "<<expected.fpr[rt]<<" fpscr "<<c.fpscr<<" expected "<<expected.fpscr<<'\n';
            throw std::runtime_error("square-root architectural state mismatch");
        }
        if(m.read(0,4)!=mem.read(0,4)||m.read(4,4)!=mem.read(4,4))throw std::runtime_error("square-root touched memory");
    }
    ++cases;
}
// Oracle computes exact square of the IEEE host's result, independently of
// the runtime digit-by-digit square-root algorithm. Multiplication is a
// bit-at-a-time full 128-bit add with explicit carries.
struct Wide{U lo,hi;};
Wide squared(U x){
    Wide z{0,0},term{x,0};
    for(unsigned i=0;i<64;++i){
        if((x>>i)&1u){const auto lo=z.lo+term.lo;z.hi+=term.hi+U(lo<z.lo);z.lo=lo;}
        term.hi=(term.hi<<1)|(term.lo>>63);term.lo<<=1;
    }
    return z;
}
int highest(Wide x){return x.hi?127-static_cast<int>(std::countl_zero(x.hi)):x.lo?63-static_cast<int>(std::countl_zero(x.lo)):-1;}
bool bit(Wide x,int pos){return pos>=0&&(pos>=64?((x.hi>>(pos-64))&1u)!=0:((x.lo>>pos)&1u)!=0);}
int compare_scaled(Wide x,int ex,Wide y,int ey){
    const int hx=highest(x),hy=highest(y);
    if(hx<0||hy<0)return hx==hy?0:hx<hy?-1:1;
    if(hx+ex!=hy+ey)return hx+ex<hy+ey?-1:1;
    for(int i=0;i<= (hx>hy?hx:hy);++i){const auto a=bit(x,hx-i),b=bit(y,hy-i);if(a!=b)return a?1:-1;}
    return 0;
}
struct Magnitude{U sig;int scale;};
Magnitude unpack(U raw,Format f){
    const auto mag=raw&~f.sign(),exp=mag>>f.fraction,frac=mag&(f.hidden()-1u);
    return {frac|(exp?f.hidden():0u),static_cast<int>(exp?exp:1u)-static_cast<int>(f.bias+f.fraction)};
}
unsigned cls(U bits,Format f){
    const bool n=(bits&f.sign())!=0;const U mag=bits&~f.sign();
    if(mag>f.inf())return 17;
    if(mag==f.inf())return n?9:5;
    if(!mag)return n?18:2;
    if(mag<f.hidden())return n?24:20;
    return n?8:4;
}
struct Result{U bits;unsigned exc;bool fr,fi;};
Result oracle(U a,Format f){
    const U mag=a&~f.sign(),quiet=f.hidden()/2;
    if(mag>f.inf())return {a|quiet,(mag&quiet)?0u:VXSNAN,false,false};
    if(!mag)return {a,0,false,false};
    if(a&f.sign())return {f.inf()|quiet,VXSQRT,false,false};
    if(mag==f.inf())return {a,0,false,false};
    U result;
    if(f.fraction==23){const volatile float x=std::bit_cast<float>(static_cast<unsigned>(a));const float y=std::sqrt(x);result=std::bit_cast<unsigned>(y);}
    else{const volatile double x=std::bit_cast<double>(a);const double y=std::sqrt(x);result=std::bit_cast<U>(y);}
    const auto x=unpack(a,f),y=unpack(result,f);
    const int cmp=compare_scaled(squared(y.sig),2*y.scale,{x.sig,0},x.scale);
    // For nonnegative values, comparing y^2 with x is equivalent to comparing
    // rounded root with exact root. This independently proves FR and FI.
    return {result,cmp?XX:0u,cmp>0,cmp!=0};
}
void expect(U a,Format f,unsigned rt,bool rc,unsigned flags){
    auto p=initial(flags);const bool single=f.fraction==23;
    p.fpr[5]=single?promote(static_cast<unsigned>(a)):a;
    auto want=p;const auto r=oracle(a,f);
    if(r.exc&~want.fpscr)want.fpscr|=FX;
    if(r.exc&(VXSNAN|VXSQRT))want.fpscr|=VX;
    want.fpscr|=r.exc;
    want.fpscr=(want.fpscr&~0x0007f000u)|(unsigned(r.fr)<<18)|(unsigned(r.fi)<<17)|(cls(r.bits,f)<<12);
    if(rc)want.cr=(want.cr&0xf0ffffffu)|((want.fpscr>>4)&0x0f000000u);
    want.fpr[rt]=single?promote(static_cast<unsigned>(r.bits)):r.bits;
    run(p,want,enc(single?59u:63u,rt,0,5,22,rc));
}
void exhaustive(){
    constexpr unsigned flags[]={0,FX|VX|VXSQRT|XX,FX|VX|VXSNAN,FX|XX};
    for(U a:raw32)for(bool rc:{false,true})for(unsigned f:flags)for(unsigned rt:{0u,5u,31u})expect(a,f32,rt,rc,f);
    for(U a:raw64)for(bool rc:{false,true})for(unsigned f:flags)for(unsigned rt:{0u,5u,31u})expect(a,f64,rt,rc,f);
    // Sweep each exponent with fractions chosen near the representable
    // range boundaries, ties and perfect-square neighborhoods; both odd/even exponents.
    for(unsigned e=0;e<255;++e)for(unsigned fr:{0u,1u,2u,0x3fffffu,0x400000u,0x400001u,0x7ffffeu,0x7fffffu})
        expect((U{e}<<23)|fr,f32,e%3?5u:0u,e&1u,flags[e%4]);
    for(unsigned e=0;e<2047;++e)for(U fr:{U{0},U{1},U{2},U{0x7ffffffffffffull},U{0x8000000000000ull},
            U{0x8000000000001ull},U{0xffffffffffffeull},U{0xfffffffffffffull}})
        expect((U{e}<<52)|fr,f64,e%3?5u:0u,e&1u,flags[e%4]);
    // Dense deterministic random coverage (positive, negative, and special raw values).
    std::mt19937 rng(730261);
    for(unsigned i=0;i<20000;++i){
        const U a=(U{rng()}<<32)|rng(),b=rng();
        expect(a,f64,i%3?0u:5u,i&1u,flags[i%4]);expect(b,f32,i%3?5u:0u,i&1u,flags[i%4]);
    }
}
void rejects(){
    auto p=initial(0);p.fpr[5]=promote(0x40800000u);
    for(unsigned op:{59u,63u})for(bool rc:{false,true}){
        // Reserved FRA and FRC fields. Nonzero reserved source must never alias.
        for(unsigned w:{enc(op,0,1,5,22,rc),enc(op,0,0,5,22+(1u<<5),rc)})run(p,p,w,Stop::unsupported);
        // FRES and FRSQRTE are implementation-dependent estimates, explicitly unsupported.
        run(p,p,enc(op,0,0,5,24,rc),Stop::unsupported);
        run(p,p,enc(op,0,0,5,26,rc),Stop::unsupported);
        for(unsigned control:{1u,2u,3u,4u,8u,0x10u,0x20u,0x40u,0x80u}){
            auto blocked=p;blocked.fpscr=control;run(blocked,blocked,enc(op,0,0,5,22,rc),Stop::model_limit);
        }
    }
    p.fpr[5]=0x3ff0000000000001ull;
    for(bool rc:{false,true})run(p,p,enc(59,0,0,5,22,rc),Stop::model_limit);
}
}
int main(){try{
    static_assert(sizeof(float)==4&&sizeof(double)==8&&std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559);
    if(std::fesetround(FE_TONEAREST)!=0)throw std::runtime_error("host RN unavailable");
    exhaustive();rejects();std::cout<<"PPU FPU sqrt: "<<cases<<" cases passed (FSQRT/FSQRTS, flags, full state)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
