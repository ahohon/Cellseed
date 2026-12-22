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




void comparisons(){
    static_assert(std::numeric_limits<float>::is_iec559);
    std::mt19937 rng(43037);
    constexpr unsigned ops[]={1034,1098,198,454,710,966,1222,1478,1734,1990};
    constexpr unsigned edge[]={0,0x80000000u,1,0x80000001u,0x007fffffu,0x807fffffu,
       0x00800000u,0x80800000u,0x00800001u,0x80800001u,0x3f7fffffu,0x3f800000u,0x3f800001u,
       0xbf800000u,0x40000000u,0xc0000000u,0x7f7fffffu,0xff7fffffu,0x7f800000u,0xff800000u,
       0x7f800001u,0xff800011u,0x7fc12345u,0xffc54321u,0x01000000u,0x01800000u,0x7f7ffffeu};
    for(unsigned xo:ops)for(unsigned i=0;i<8192;++i){
        auto p=initial(rng,i),want=p;
        const bool extremum=xo==1034||xo==1098;
        const unsigned kind=xo%1024;
        const unsigned a=(i/8)%32,b=(i/32+7)%32,d=i%3==0?a:i%3==1?b:(i+19)%32;
        // Cycle NJ and initial SAT independently for each Cartesian pair.
        p.vscr=(i&1?0x10000u:0)|(i&2?1u:0);
        for(unsigned j=0;j<4;++j){
            std::uint32_t x,y;
            if(i<4096){
                const unsigned k=(i/4+j)%(std::size(edge)*std::size(edge));
                x=edge[k/std::size(edge)];y=edge[k%std::size(edge)];
            }else if(i<5120){
                switch(i/4%4){
                    case 0:x=0x3f800000u;y=0x40000000u;break;
                    case 1:x=0x40000000u;y=0x3f800000u;break;
                    case 2:x=0x3f800000u;y=x;break;
                    default:x=j%2?0x3f800000u:0x40000000u;y=0x3f800000u;break;
                }
            }else{
                x=static_cast<std::uint32_t>(rng());y=static_cast<std::uint32_t>(rng());
                if(i%8==0)y=x;
            }
            write(p.vr[a],32*j,32,x);write(p.vr[b],32*j,32,y);
        }
        want=p;unsigned yes=0;
        for(unsigned j=0;j<4;++j){
            const auto val=[&](unsigned reg){
                auto raw=static_cast<std::uint32_t>(lane(p.vr[reg],32*j,32));
                const auto f=std::bit_cast<float>(raw);
                if((p.vscr&0x10000u)&&std::fpclassify(f)==FP_SUBNORMAL)raw=std::bit_cast<std::uint32_t>(std::copysign(0.0f,f));
                return raw;
            };
            const auto ar=val(a),br=val(b);
            const float x=std::bit_cast<float>(ar),y=std::bit_cast<float>(br);
            std::uint32_t z;
            if(extremum){
                // Host numerical comparison independent of runtime bit ordering.
                if(std::isnan(x))z=ar|0x00400000u;
                else if(std::isnan(y))z=br|0x00400000u;
                else if(x==0&&y==0){
                    const bool sign=xo==1034?(std::signbit(x)&&std::signbit(y)):(std::signbit(x)||std::signbit(y));
                    z=std::bit_cast<std::uint32_t>(sign?-0.0f:0.0f);
                }else z=(xo==1034?x>y:x<y)?ar:br;
            }else if(kind==966){
                z=(!(x<=y)?0x80000000u:0u)|(!(x>=-y)?0x40000000u:0u);
                yes+=z==0;
            }else{
                const bool pred=kind==198?x==y:kind==454?x>=y:x>y;
                z=pred?UINT32_MAX:0u;yes+=pred;
            }
            write(want.vr[d],32*j,32,z);
        }
        if(!extremum&&(xo&1024u)){
            const unsigned flags=kind==966?(yes==4?2u:0u):yes==4?8u:yes==0?2u:0u;
            want.cr=(want.cr&~0xf0u)|(flags<<4);
        }
        run(p,want,word(d,a,b,xo));
    }
    std::cout<<"PPU VMX FP extrema/compare: "<<cases<<" cases passed (IEEE oracle, NJ, CR6, complete state)\n";
}
}
int main(){try{comparisons();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
