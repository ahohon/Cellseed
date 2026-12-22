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




bool exact_reference(std::uint32_t raw,unsigned xo,bool nj,std::uint32_t& result){
    float x=std::bit_cast<float>(raw);
    if(nj&&std::fpclassify(x)==FP_SUBNORMAL)x=std::copysign(0.0f,x);
    float r=0;
    if(std::isnan(x)){result=raw|0x00400000u;return true;}
    const float inf=std::numeric_limits<float>::infinity();
    switch(xo){
    case 266:
        if(x==0)r=std::copysign(inf,x);
        else if(std::isinf(x))r=std::copysign(0.0f,x);
        else return false;
        break;
    case 330:
        if(x==0)r=std::copysign(inf,x);
        else if(x<0){result=0x7fc00000u;return true;}
        else if(std::isinf(x))r=0;
        else return false;
        break;
    case 394:
        if(x==0)r=1;
        else if(std::isinf(x))r=x>0?inf:0;
        else return false;
        break;
    case 458:{
        if(x==0)r=-inf;
        else if(x<0){result=0x7fc00000u;return true;}
        else if(std::isinf(x))r=inf;
        else{
            int exponent=0;
            if(std::frexp(x,&exponent)!=0.5f)return false;
            r=static_cast<float>(exponent-1);
        }
        break;
    }
    default:throw std::runtime_error("bad reference op");
    }
    result=std::bit_cast<std::uint32_t>(r);return true;
}
void estimates(){
    std::mt19937 rng(4387);
    constexpr unsigned ops[]={266,330,394,458};
    constexpr unsigned edge[]={0,0x80000000u,0x7f800000u,0xff800000u,0x7fc12345u,0xffc54321u,
        0x7f800001u,0xff800001u,1,0x80000001u,0x007fffffu,0x807fffffu,
        0x3f800000u,0xbf800000u,0x3f800001u,0xbf800001u,0x00800000u,0x80800000u};
    unsigned rejected=0,accepted=0;
    for(unsigned xo:ops)for(unsigned i=0;i<8192;++i){
        auto p=initial(rng,i),want=p;
        const unsigned b=(i/8)%32,d=i%2?b:(b+3)%32;
        p.vscr=(i&2?0x10000u:0)|(i&4?1u:0);
        for(unsigned j=0;j<4;++j){
            std::uint32_t x;
            if(i<1024)x=edge[(i/8+j)%std::size(edge)];
            else if(i<2048){
                // Guaranteed outcomes for all estimate operations; random NaN payloads, +/-0 and +/-Inf.
                x=(i+j)%3==0?((rng()&0x807fffffu)|0x7f800001u):(i+j)%3==1?(rng()&0x80000000u):((rng()&0x80000000u)|0x7f800000u);
            }else if(i<4096){
                // Mixed successful lanes surrounding a hardware-dependent finite lane.
                x=j==i%4?static_cast<std::uint32_t>(rng()&0x7fffffffu):edge[j];
            }else if(i<6144){
                // Every power-of-two exponent, scalar bit-exact log2 guaranteed.
                const int exp=static_cast<int>((i/8+j)%277)-149;
                x=std::bit_cast<std::uint32_t>(std::ldexp(1.0f,exp));
            }else x=static_cast<std::uint32_t>(rng());
            write(p.vr[b],32*j,32,x);
        }
        want=p;bool ok=true;
        for(unsigned j=0;j<4;++j){
            std::uint32_t y=0;
            if(!exact_reference(static_cast<std::uint32_t>(lane(p.vr[b],32*j,32)),xo,(p.vscr&0x10000u)!=0,y)){
                ok=false;break;
            }
            write(want.vr[d],32*j,32,y);
        }
        if(ok){run(p,want,word(d,0,b,xo));++accepted;}
        else{run(p,p,word(d,0,b,xo),Stop::model_limit);++rejected;}
    }
    for(unsigned xo:ops){auto p=initial(rng,150);run(p,p,word(0,1,5,xo),Stop::unsupported);}
    if(!accepted||!rejected)throw std::runtime_error("missing cases");
    std::cout<<"PPU VMX estimate exact subset: "<<cases<<" cases passed ("<<accepted<<" exact, "<<rejected<<" model-limit, 4 reserved)\n";
}
}
int main(){try{estimates();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
