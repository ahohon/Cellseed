#include "cellseed/cpu.hpp"
#include <array>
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
// Independent signed magnitude interpretation.
S numeric(U x,unsigned width,bool s){
    const U top=U{1}<<(width-1u),mask=(top*2u)-1u;
    return s&&(x&top)?-static_cast<S>((x^mask)+1u):static_cast<S>(x);
}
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


void multiply_add(){
    std::mt19937 rng(667713);
    constexpr unsigned ops[]={32,33,34,36,37,38,39,40,41};
    constexpr unsigned edge[]={0,1,0x7fff,0x8000,0x8001,0xffff,0x4000,0xc000};
    for(unsigned xo:ops)for(unsigned i=0;i<4096;++i){
        auto p=initial(rng,i); const unsigned c=(i%32), d=i%4==0?3:i%4==1?5:i%4==2?c:(i+19)%32;
        // Exact corner products and additions, including simultaneous saturation and aliasing.
        if(i<512){
            for(unsigned k=0;k<8;++k){
                write(p.vr[3],k*16,16,edge[(i+k)%8]);
                write(p.vr[5],k*16,16,edge[(i/8+k)%8]);
                write(p.vr[c],k*16,16,edge[(i/64+k)%8]);
            }
        }
        auto want=p;
        const auto clamp=[&](S x,S lo,S hi)->S{
            if(x<lo){want.vscr|=1;return lo;}
            if(x>hi){want.vscr|=1;return hi;}
            return x;
        };
        // Shift-and-add product oracle: separate signs and absolute magnitudes.
        const auto mul=[](S a,S b){
            U x=static_cast<U>(a<0?-a:a),y=static_cast<U>(b<0?-b:b),r=0;
            while(y){if(y&1)r+=x;x*=2;y/=2;}
            return (a<0)!=(b<0)?-static_cast<S>(r):static_cast<S>(r);
        };
        if(xo<=34){
            for(unsigned k=0;k<8;++k){
                const unsigned pos=k*16;
                const bool s=xo!=34;
                const S a=numeric(lane(p.vr[3],pos,16),16,s),b=numeric(lane(p.vr[5],pos,16),16,s),z=numeric(lane(p.vr[c],pos,16),16,s);
                S r=mul(a,b);
                if(s){if(xo==33)r+=16384;
                    // mathematically floor division, rather than implementation signed right shift
                    r=r/32768-(r%32768<0);
                    r=clamp(r+z,-32768,32767);
                }else r+=z;
                write(want.vr[d],pos,16,static_cast<U>(r));
            }
        }else{
            for(unsigned k=0;k<4;++k){
                const unsigned pos=k*32;
                const bool sa=xo==37||xo==40||xo==41, sb=xo==40||xo==41;
                const unsigned bits=xo<=37?8u:16u;
                S r=numeric(lane(p.vr[c],pos,32),32,sa);
                for(unsigned j=0;j<32;j+=bits)
                    r+=mul(numeric(lane(p.vr[3],pos+j,bits),bits,sa),numeric(lane(p.vr[5],pos+j,bits),bits,sb));
                if(xo==39)r=clamp(r,0,4294967295ll);
                if(xo==41)r=clamp(r,-2147483648ll,2147483647ll);
                write(want.vr[d],pos,32,static_cast<U>(r));
            }
        }
        run(p,want,word(d,3,5,(c<<6)|xo));
    }
}
}
int main(){try{
    multiply_add();
    std::cout<<"PPU VMX multiply-add: "<<cases<<" cases passed (VA-form, all aliases, saturation, complete state)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
