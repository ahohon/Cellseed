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



void fp_round_convert(){
    static_assert(std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559);
    if(std::fesetround(FE_TONEAREST)!=0)throw std::runtime_error("host rounding setup");
    const unsigned ops[]={522,586,650,714,778,842,906,970};
    const std::uint32_t edge[]={0,0x80000000u,1,0x80000001u,0x007fffffu,0x807fffffu,
       0x00800000u,0x80800000u,0x3effffffu,0x3f000000u,0x3f000001u,0x3fc00000u,
       0x40200000u,0xbf000000u,0xbfc00000u,0xc0200000u,0x4affffffu,0xcaffffffu,
       0x4b000000u,0x4effffffu,0x4f000000u,0xcf000000u,0xcf000001u,0x4f7fffffu,0x4f800000u,
       0x7f800000u,0xff800000u,0x7f800001u,0xffbfffffu,0x7fc12345u,0xffc54321u,
       0x00ffffffu,0x01000001u,0x7fffffffu,0xffffffffu};
    std::mt19937 rng(816593);
    for(unsigned xo:ops)for(unsigned i=0;i<8192;++i){
        auto p=initial(rng,i),want=p;
        const unsigned b=(i/32)%32,d=i%2?b:(b+1)%32,scale=xo<=714?0:i%32;
        // Every scale with all important endpoints, ties, NaNs, signed zero, denormals.
        for(unsigned j=0;j<4;++j){
            const auto idx=(i/32+j)%std::size(edge);
            const auto raw=i<2*32*std::size(edge)?edge[idx]:static_cast<std::uint32_t>(rng());
            write(p.vr[b],32*j,32,raw);
        }
        p.vscr=(i/32&1?0x10000u:0)|(i/64&1?1u:0u);want=p;
        for(unsigned j=0;j<4;++j){
            auto raw=static_cast<std::uint32_t>(lane(p.vr[b],32*j,32));
            std::uint32_t result;
            if(xo==778||xo==842){
                const double val=xo==842?static_cast<double>(std::bit_cast<std::int32_t>(raw)):static_cast<double>(raw);
                result=std::bit_cast<std::uint32_t>(static_cast<float>(std::ldexp(val,-static_cast<int>(scale))));
            }else{
                float val=std::bit_cast<float>(raw);
                if((p.vscr&0x10000u)&&std::fpclassify(val)==FP_SUBNORMAL)val=std::copysign(0.0f,val);
                if(xo<=714){
                    if(std::isnan(val))result=raw|0x00400000u;
                    else {
                        const float r=xo==522?std::nearbyint(val):xo==586?std::trunc(val):xo==650?std::ceil(val):std::floor(val);
                        result=std::bit_cast<std::uint32_t>(r);
                    }
                }else if(std::isnan(val))result=0;
                else{
                    const double v=std::trunc(std::ldexp(static_cast<double>(val),static_cast<int>(scale)));
                    const double lo=xo==970?-2147483648.0:0,hi=xo==970?2147483647.0:4294967295.0;
                    if(v<lo){result=static_cast<std::uint32_t>(static_cast<std::int64_t>(lo));want.vscr|=1;}
                    else if(v>hi){result=static_cast<std::uint32_t>(static_cast<std::int64_t>(hi));want.vscr|=1;}
                    else result=static_cast<std::uint32_t>(static_cast<std::int64_t>(v));
                }
            }
            write(want.vr[d],32*j,32,result);
        }
        run(p,want,word(d,scale,b,xo));
    }
    for(unsigned xo:{522u,586u,650u,714u}){
        auto p=initial(rng,150);run(p,p,word(0,1,5,xo),Stop::unsupported);
    }
}
}
int main(){try{
    fp_round_convert();
    std::cout<<"PPU VMX FP round/convert: "<<cases<<" cases passed (IEEE oracle, NJ, SAT, complete state)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
