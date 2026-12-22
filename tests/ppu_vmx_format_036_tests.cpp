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




void formatting(){
    std::mt19937 rng(56233);
    // Splat selectors include every reserved encoding; signed immediate bit pattern is a separate field.
    constexpr unsigned ops_s[]={524,588,652,780,844,908};
    unsigned rejected=0;
    for(unsigned xo:ops_s)for(unsigned i=0;i<2048;++i){
        auto p=initial(rng,i),want=p;
        const unsigned width=(xo==524||xo==780)?8:xo==588||xo==844?16:32;
        const bool immediate=xo>=780;
        const unsigned sel=i%32,b=immediate?(i%64<32?0:1):(i/32)%32,d=i%3==0?b:i%32;
        if(immediate?b!=0:sel>=128/width){
            run(p,p,word(d,sel,b,xo),Stop::unsupported);++rejected;continue;
        }
        // Independent bit-level repeating data source, signed five-bit immediate sign extension.
        for(unsigned j=0;j<128;++j){
            bool value;
            if(immediate){const unsigned k=width-1-j%width;value=(sel>>(k<5?k:4))&1u;}
            else value=bit(p.vr[b],sel*width+j%width);
            put(want.vr[d],j,value);
        }
        run(p,want,word(d,sel,b,xo));
    }
    const unsigned ops_pack[]={14,78,142,206,270,334,398,462};
    for(unsigned xo:ops_pack)for(unsigned i=0;i<2048;++i){
        auto p=initial(rng,i),want=p;
        const unsigned width=(xo%128==14)?8:16,mode=xo/128;
        const unsigned a=i%32,b=(i/32)%32,d=i%3==0?a:i%3==1?b:(i+19)%32;
        // Exact endpoint and neighbouring inputs in both source halves, then random data.
        if(i<512){
            const U top=U{1}<<(width-1),mask=(top*2u)-1u;
            const U edge[]={0,1,top-1,top,top+1,mask-1,mask,mask+1,mask+2,
                            U{0}-top,U{0}-top-1,U{0}-top+1,U{0}-1,
                            U{1}<<(2*width-1),(U{1}<<(2*width-1))-1};
            for(unsigned k=0;k<128/(2*width);++k){
                write(p.vr[a],k*2*width,2*width,edge[(i+k)%std::size(edge)]);
                write(p.vr[b],k*2*width,2*width,edge[(i/8+k)%std::size(edge)]);
            }
            want=p;
        }
        const S mod=S{1}<<width, full=mod*mod;
        for(unsigned j=0;j<128/width;++j){
            const auto &v=j<64/width?p.vr[a]:p.vr[b];
            const U x=lane(v,(j%(64/width))*2*width,2*width);
            S z=static_cast<S>(x);
            if(mode>=2&&z>=full/2)z-=full;
            if(mode){
                const S lo=mode==3?-mod/2:0,hi=mode==3?mod/2-1:mod-1;
                if(z<lo){z=lo;want.vscr|=1;}
                if(z>hi){z=hi;want.vscr|=1;}
            }
            write(want.vr[d],j*width,width,static_cast<U>(z));
        }
        run(p,want,word(d,a,b,xo));
    }
    for(unsigned xo:{42u,43u})for(unsigned i=0;i<4096;++i){
        auto p=initial(rng,i),want=p;
        const unsigned a=(i/16)%32,b=(i/32+7)%32,c=i%32,d=i%4==0?a:i%4==1?b:i%4==2?c:(i+11)%32;
        for(unsigned j=0;j<128;++j){
            bool out;
            if(xo==42)out=bit(bit(p.vr[c],j)?p.vr[b]:p.vr[a],j);
            else{
                const unsigned k=static_cast<unsigned>(lane(p.vr[c],j/8*8,8)%32);
                out=bit(k<16?p.vr[a]:p.vr[b],(k%16)*8+j%8);
            }
            put(want.vr[d],j,out);
        }
        run(p,want,word(d,a,b,(c<<6)|xo));
    }
    std::cout<<"PPU VMX formatting: "<<cases<<" cases passed ("<<rejected<<" reserved, splat/pack/select/permute, complete state)\n";
}
}
int main(){try{formatting();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
