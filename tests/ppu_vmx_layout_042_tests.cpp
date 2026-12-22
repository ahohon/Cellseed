#include "cellseed/cpu.hpp"
#include <array>
#include <bit>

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




void layout(){
    std::mt19937 rng(42037);
    unsigned reserved=0,limited=0;
    for(unsigned i=0;i<4096;++i){
        auto p=initial(rng,i),want=p;
        const unsigned a=(i/8)%32,b=(i/32+7)%32,d=i%3==0?a:i%3==1?b:(i+19)%32;
        const unsigned sh=i%32;
        if(sh>=16){run(p,p,word(d,a,b,(sh<<6)|44),Stop::unsupported);++reserved;continue;}
        for(unsigned j=0;j<128;++j){
            const unsigned k=j+sh*8;
            put(want.vr[d],j,k<128?bit(p.vr[a],k):bit(p.vr[b],k-128));
        }
        run(p,want,word(d,a,b,(sh<<6)|44));
    }
    for(unsigned xo:{12u,76u,140u,268u,332u,396u})for(unsigned i=0;i<4096;++i){
        auto p=initial(rng,i),want=p;
        const unsigned a=(i/8)%32,b=(i/32+7)%32,d=i%3==0?a:i%3==1?b:(i+19)%32;
        const unsigned width=xo%256==12?8:xo%256==76?16:32;
        for(unsigned j=0;j<128;++j){
            const unsigned src=(xo>=256?64u:0u)+(j/width/2)*width+j%width;
            put(want.vr[d],j,bit((j/width)%2?p.vr[b]:p.vr[a],src));
        }
        run(p,want,word(d,a,b,xo));
    }
    for(unsigned xo:{1036u,1100u,452u,708u})for(unsigned i=0;i<4096;++i){
        auto p=initial(rng,i),want=p;
        const unsigned a=(i/8)%32,b=(i/32+7)%32,d=i%3==0?a:i%3==1?b:(i+19)%32;
        const bool octet=xo==1036||xo==1100,right=xo==1100||xo==708;
        const unsigned sh=octet?i%16:i%8;
        if(octet){
            // Only bits 121:124 of B specify octet count; leave surrounding bits noisy.
            write(p.vr[b],121,4,sh);
        }else{
            for(unsigned j=0;j<16;++j)write(p.vr[b],j*8+5,3,sh);
            if(i%3==0)write(p.vr[b],(i%16)*8+5,3,(sh+1)%8);
        }
        want=p;
        if(!octet&&i%3==0){run(p,p,word(d,a,b,xo),Stop::model_limit);++limited;continue;}
        for(unsigned j=0;j<128;++j){
            const int src=static_cast<int>(j)+(right?-1:1)*static_cast<int>(sh*(octet?8:1));
            put(want.vr[d],j,src>=0&&src<128&&bit(p.vr[a],static_cast<unsigned>(src)));
        }
        run(p,want,word(d,a,b,xo));
    }
    std::cout<<"PPU VMX layout/shift: "<<cases<<" cases passed ("<<reserved<<" reserved, "<<limited<<" model-limit, complete state)\n";
}
}
int main(){try{layout();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
