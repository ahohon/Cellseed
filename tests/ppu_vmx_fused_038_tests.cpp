#include "cellseed/cpu.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cfenv>
#include <limits>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
using namespace cellseed;
using V=Ppu::Vector;
using U=std::uint64_t;
using S=std::int64_t;
std::size_t cases=0;

constexpr unsigned word(unsigned dest,unsigned a,unsigned b,unsigned xo){return (4u<<26)|(dest<<21)|(a<<16)|(b<<11)|xo;}
bool same(const Ppu& a,const Ppu& b){return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.fpscr==b.fpscr&&a.cr==b.cr&&a.xer==b.xer&&a.lr==b.lr&&a.ctr==b.ctr&&a.pc==b.pc;}
void run(Ppu p,Ppu expected,unsigned op,Stop reason=Stop::running){
    Memory mem(16);mem.write(4,4,0xdeadbeefu);mem.write(0,4,op);const auto before=mem;
    if(reason==Stop::running)expected.pc=4;
    for(bool single:{false,true}){
        auto c=p;auto m=mem;const auto r=single?c.step(m):c.run(m,1);
        const auto stop=(!single&&reason==Stop::running)?Stop::budget:reason;
        if(r.reason!=stop||r.retired!=unsigned(reason==Stop::running)||r.pc!=(stop==Stop::budget?4u:0u)||r.opcode!=(stop==Stop::budget?0u:op)||!same(c,expected)){
            std::cerr<<std::hex<<"word "<<op<<" VSCR "<<c.vscr<<" expected "<<expected.vscr<<" CR "<<c.cr<<" expected "<<expected.cr<<'\n';
            throw std::runtime_error("full state mismatch");
        }
        for(unsigned i=0;i<m.size();++i)if(m.read(i,1)!=before.read(i,1))throw std::runtime_error("vector compute changed memory");
    }
    ++cases;
}
// Oracle accesses lanes with an explicit MSB-first bit walk rather than byte assembly.
bool bit(const V& a,unsigned i){return (a[i/8]>>(7-i%8))&1u;}
void put(V& a,unsigned i,bool v){const unsigned mask=1u<<(7-i%8);a[i/8]=static_cast<std::uint8_t>((a[i/8]&~mask)|(v?mask:0u));}
U lane(const V& a,unsigned start,unsigned width){U v=0;for(unsigned i=0;i<width;++i)v=v*2+unsigned(bit(a,start+i));return v;}
void write(V& a,unsigned start,unsigned width,U x){for(unsigned i=0;i<width;++i)put(a,start+i,((x>>(width-1-i))&1u)!=0);}
Ppu initial(std::mt19937& rng,unsigned pattern){
    Ppu p;
    p.lr=123;p.ctr=456;p.xer=0xe000007fu;p.cr=0xabcdef93u;p.fpscr=0x80014000u;
    p.vscr=(pattern&1u?1u:0u)|(pattern&2u?0x10000u:0u);
    for(unsigned i=0;i<32;++i){p.gpr[i]=(U{rng()}<<32)|rng();p.fpr[i]=(U{rng()}<<32)|rng();for(auto& byte:p.vr[i])byte=static_cast<std::uint8_t>(rng());}
    // Deliberate zero, repeated extremes, alternating sign and equal operands; remaining random.
    if(pattern<16){
        constexpr unsigned bytes[][2]={{0,0},{255,255},{127,1},{128,255},{128,127},{0,255},{255,0},{1,1},
                                       {127,127},{128,128},{127,128},{128,1},{1,255},{255,1},{0,1},{1,0}};
        p.vr[3].fill(static_cast<std::uint8_t>(bytes[pattern][0]));p.vr[5].fill(static_cast<std::uint8_t>(bytes[pattern][1]));
    } else if(pattern<32) {
        constexpr U vals[]={0,1,0x7fffffffu,0x80000000u,UINT32_MAX,0x7fff7fffu,0x80008000u,0x80000001u};
        for(unsigned i=0;i<4;++i){write(p.vr[3],32*i,32,vals[(pattern+i)%8]);write(p.vr[5],32*i,32,vals[(pattern+2*i)%8]);}
    }
    return p;
}




std::uint32_t reference(std::uint32_t ar,std::uint32_t br,std::uint32_t cr,unsigned xo,bool nj){
    const bool mul=xo==46||xo==47,sub=xo==74||xo==47,neg=xo==47;
    const auto to_float=[&](std::uint32_t v){
        const auto f=std::bit_cast<float>(v);
        return nj&&std::fpclassify(f)==FP_SUBNORMAL?std::copysign(0.0f,f):f;
    };
    float a=to_float(ar),b=to_float(br),c=to_float(cr);
    if(std::isnan(a))return ar|0x00400000u;
    if(std::isnan(b))return br|0x00400000u;
    if(mul&&std::isnan(c))return cr|0x00400000u;
    if(sub)b=-b;
    float r=mul?std::fma(a,c,b):a+b;
    // ISA invalid result is a fixed positive quiet NaN, independent of host.
    if(std::isnan(r))return 0x7fc00000u;
    if(nj&&std::isfinite(a)&&std::isfinite(b)&&(!mul||std::isfinite(c))){
        // Binary32 multiplication is exact in binary64, even at extremes.
        // Error-free TwoSum recovers the *exact* sign of the addition residual
        // at the minimum-normal boundary; no shared grid or rounding algorithm.
        const double x=mul?static_cast<double>(a)*c:a,y=b;
        const double hi=x+y, bb=hi-x;
        const double lo=(x-(hi-bb))+(y-bb);
        const double min=std::numeric_limits<float>::min();
        const bool tiny=std::fabs(hi)<min||(std::fabs(hi)==min&&lo!=0&&std::signbit(lo)!=std::signbit(hi));
        if(tiny)r=std::copysign(0.0f,r);
    }
    const auto raw=std::bit_cast<std::uint32_t>(r);
    return neg?raw^0x80000000u:raw;
}
void arithmetic(){
    static_assert(std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559);
    if(std::fesetround(FE_TONEAREST)!=0)throw std::runtime_error("host rounding setup");
    const unsigned ops[]={10,74,46,47};
    constexpr unsigned edge[]={0,0x80000000u,1,0x80000001u,0x007fffffu,0x807fffffu,
       0x00800000u,0x80800000u,0x00800001u,0x80800001u,0x3f7fffffu,0x3f800000u,0x3f800001u,
       0xbf800000u,0x40000000u,0xc0000000u,0x7f7fffffu,0xff7fffffu,0x7f800000u,0xff800000u,
       0x7f800001u,0xff800011u,0x7fc12345u,0xffc54321u,0x00800002u,0x01000000u,0x01800000u};
    std::mt19937 rng(38037);
    for(unsigned xo:ops)for(unsigned i=0;i<16384;++i){
        auto p=initial(rng,i),want=p;
        const bool mul=xo==46||xo==47;
        const unsigned a=(i/8)%32,b=(i/32+7)%32,c=i%32,d=i%4==0?a:i%4==1?b:i%4==2?c:(i+19)%32;
        p.vscr=(i&1?0x10000u:0)|(i&2?1u:0);want=p;
        for(unsigned j=0;j<4;++j){
            std::uint32_t x,y,z;
            if(i<4096){
                x=edge[(i/8+j)%std::size(edge)];y=edge[(i/216+3*j)%std::size(edge)];z=edge[(i/32+2*j)%std::size(edge)];
            }else if(i<8192){
                // Cancellation and near-tininess correlated products with arbitrary fractions.
                x=(static_cast<std::uint32_t>(rng())&0x807fffffu)|((i%254+1)<<23);
                z=(static_cast<std::uint32_t>(rng())&0x807fffffu)|((i/32%254+1)<<23);
                const float f=std::bit_cast<float>(x)*std::bit_cast<float>(z);
                y=std::bit_cast<std::uint32_t>(xo==47?f:-f);
                if(i%3==0&&std::isfinite(f))y^=1;
            }else{
                x=static_cast<std::uint32_t>(rng());y=static_cast<std::uint32_t>(rng());z=static_cast<std::uint32_t>(rng());
            }
            write(p.vr[a],32*j,32,x);write(p.vr[b],32*j,32,y);
            if(mul)write(p.vr[c],32*j,32,z);
        }
        want=p;
        for(unsigned j=0;j<4;++j){
            const auto v=reference(static_cast<std::uint32_t>(lane(p.vr[a],32*j,32)),
                                   static_cast<std::uint32_t>(lane(p.vr[b],32*j,32)),
                                   static_cast<std::uint32_t>(lane(p.vr[c],32*j,32)),xo,(p.vscr&0x10000u)!=0);
            write(want.vr[d],32*j,32,v);
        }
        run(p,want,word(d,a,b,mul?(c<<6)|xo:xo));
    }
    // Before-rounding tininess: min-normal minus an arbitrarily tiny exact
    // normal-product contribution would round back up to min-normal in NJ=0.
    for(unsigned xo:{46u,47u})for(bool nj:{false,true}){
        auto p=initial(rng,150);p.vscr=nj?0x10000u:0u;
        for(unsigned j=0;j<4;++j){
            write(p.vr[3],32*j,32,xo==46?0x80800000u:0x00800000u);
            write(p.vr[5],32*j,32,0x00800000u);
            write(p.vr[7],32*j,32,0x00800000u);
        }
        auto want=p;
        for(unsigned j=0;j<4;++j)write(want.vr[0],32*j,32,nj?0u:0x00800000u);
        run(p,want,word(0,3,5,(7u<<6)|xo));
    }
    std::cout<<"PPU VMX fused arithmetic: "<<cases<<" cases passed (IEEE FMA oracle, NJ pre-round tininess, complete state)\n";
}
}
int main(){try{arithmetic();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
