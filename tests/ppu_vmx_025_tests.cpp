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
constexpr unsigned n=1024;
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
unsigned dest(unsigned i){return i%3==0?3:i%3==1?5:0;}
void multiply(){
    constexpr unsigned ops[]={8,72,264,328,520,584,776,840};
    std::mt19937 rng(91452);
    for(unsigned xo:ops)for(unsigned i=0;i<n;++i){
        auto p=initial(rng,i),want=p;const auto d=dest(i);
        const unsigned width=(xo==72||xo==328||xo==584||xo==840)?16u:8u;
        const bool even=xo>=520,s=(xo>=264&&xo<=328)||xo>=776;
        const auto a=p.vr[3],b=p.vr[5];
        for(unsigned j=0;j<128;j+=width*2){
            const unsigned start=j+(even?0u:width);
            const auto v=numeric(lane(a,start,width),width,s),w=numeric(lane(b,start,width),width,s);
            // Shift-add multiplication over absolute magnitudes, restore sign separately.
            const U av=static_cast<U>(v<0?-v:v),bv=static_cast<U>(w<0?-w:w);
            U prod=0;for(unsigned k=0;k<width;++k)if((bv>>k)&1u)prod+=av<<k;
            if((v<0)!=(w<0))prod=U{0}-prod;
            write(want.vr[d],j,2*width,prod);
        }
        run(p,want,word(d,3,5,xo));
    }
}
void sum_across(){
    constexpr unsigned ops[]={1928,1672,1544,1800,1608};
    std::mt19937 rng(10184);
    for(unsigned xo:ops)for(unsigned i=0;i<n;++i){
        auto p=initial(rng,i),want=p;const auto d=dest(i);
        want.vr[d]={};
        const auto a=p.vr[3],b=p.vr[5];
        constexpr S hi_s=2147483647,lo_s=-2147483648ll,hi_u=4294967295ll;
        // Independent formula for each output word, unlike group/stride implementation.
        for(unsigned j=0;j<4;++j){
            const bool s=xo!=1544;
            S v=numeric(lane(b,j*32,32),32,s);
            if(xo==1928){if(j!=3)continue;for(unsigned k=0;k<4;++k)v+=numeric(lane(a,k*32,32),32,true);}
            else if(xo==1672){if((j&1u)==0)continue;v+=numeric(lane(a,j*32,32),32,true)+numeric(lane(a,(j-1)*32,32),32,true);}
            else if(xo==1608){v+=numeric(lane(a,j*32,16),16,true)+numeric(lane(a,j*32+16,16),16,true);}
            else for(unsigned k=0;k<4;++k)v+=numeric(lane(a,j*32+k*8,8),8,s);
            if(v>(s?hi_s:hi_u)){v=s?hi_s:hi_u;want.vscr|=1;}
            if(v<(s?lo_s:0)){v=s?lo_s:0;want.vscr|=1;}
            write(want.vr[d],j*32,32,static_cast<U>(v));
        }
        run(p,want,word(d,3,5,xo));
    }
}
void extrema_average(){
    constexpr unsigned ops[]={2,66,130,258,322,386,514,578,642,770,834,898,1026,1090,1154,1282,1346,1410};
    std::mt19937 rng(23118);
    for(unsigned xo:ops)for(unsigned i=0;i<n;++i){
        auto p=initial(rng,i),want=p;const auto d=dest(i),width=(xo%256u==2?8u:xo%256u==66?16u:32u);
        const bool s=(xo/256)%2!=0;
        for(unsigned j=0;j<128;j+=width){
            const U x=lane(p.vr[3],j,width),y=lane(p.vr[5],j,width);
            U z=0;
            if(xo>=1026){
                // Signed ceiling of half(sum) through division/remainder, not arithmetic shift.
                const S sum=numeric(x,width,s)+numeric(y,width,s);
                z=static_cast<U>(sum/2+(sum%2>0?1:0));
            } else {
                // Signed ordering via sign-bit bias, no host signed conversion.
                const U bias=s?U{1}<<(width-1u):0;
                const bool lt=(x^bias)<(y^bias);
                z=xo>=514?(lt?x:y):(lt?y:x);
            }
            write(want.vr[d],j,width,z);
        }
        run(p,want,word(d,3,5,xo));
    }
}
void compare_lanes(){
    constexpr unsigned ops[]={6,70,134,518,582,646,774,838,902};
    std::mt19937 rng(92348);
    for(unsigned xo:ops)for(bool rc:{false,true})for(unsigned i=0;i<n;++i){
        auto p=initial(rng,i),want=p;const auto d=dest(i),width=(xo%256u==6?8u:xo%256u==70?16u:32u);
        unsigned yes=0;
        for(unsigned j=0;j<128;j+=width){
            const U x=lane(p.vr[3],j,width),y=lane(p.vr[5],j,width);
            const bool result=xo<518?x==y:xo<774?x>y:numeric(x,width,true)>numeric(y,width,true);
            yes+=unsigned(result);
            for(unsigned k=0;k<width;++k)put(want.vr[d],j+k,result);
        }
        if(rc){const unsigned f=yes==128/width?8u:!yes?2u:0u;want.cr=(p.cr&0xffffff0fu)|(f*16u);}
        run(p,want,word(d,3,5,xo+(rc?1024u:0u)));
    }
}
void rotate_shift(){
    constexpr unsigned ops[]={4,68,132,260,324,388,516,580,644,772,836,900};
    std::mt19937 rng(61692);
    for(unsigned xo:ops)for(unsigned i=0;i<n;++i){
        auto p=initial(rng,i),want=p;const auto d=dest(i),width=(xo%256u==4?8u:xo%256u==68?16u:32u);
        if(i<64){for(unsigned j=0;j<128;j+=width)write(p.vr[5],j,width,i);want=p;}
        for(unsigned j=0;j<128;j+=width){
            const unsigned sh=static_cast<unsigned>(lane(p.vr[5],j,width)%width);
            // Bit oracle calculates each destination from source bit position.
            for(unsigned k=0;k<width;++k){
                bool out;
                if(xo<260)out=bit(p.vr[3],j+(k+sh)%width);
                else if(xo<516)out=k+sh<width&&bit(p.vr[3],j+k+sh);
                else out=k>=sh?bit(p.vr[3],j+k-sh):xo>=772&&bit(p.vr[3],j);
                put(want.vr[d],j+k,out);
            }
        }
        run(p,want,word(d,3,5,xo));
    }
}
void rejected(){
    std::mt19937 rng(813);auto p=initial(rng,256);
    // No adjacent encodings or shifted Rc bit alias to supported instructions.
    // 966 is now valid VCMPBFP; 967 is its still-reserved low-bit mutation.
    for(unsigned xo:{9u,136u,137u,201u,320u,262u,326u,390u,967u,1929u,1411u,901u})run(p,p,word(0,3,5,xo),Stop::unsupported);
}
}
int main(){try{
    multiply();sum_across();extrema_average();compare_lanes();rotate_shift();rejected();
    std::cout<<"PPU VMX 0.25: "<<cases<<" cases passed (multiply, sum, avg/extrema, compare, rotate/shift)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
