#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint32_t;
using Q=Spu::Quad;
using H=std::array<std::uint16_t,8>;
static unsigned ah_cases=0,bisl_cases=0,rejections=0;
static constexpr U rr(U op,U rd,U ra,U rb){return (op<<21)|(rb<<14)|(ra<<7)|rd;}
static H halves(const Q& q){
    H a{};for(unsigned i=0;i<8;++i)a[i]=static_cast<std::uint16_t>(q[i/2]>>(i%2?0:16));
    return a;
}
static Q pack(const H& a){
    Q q{};for(unsigned i=0;i<8;++i)q[i/2]=q[i/2]*65536u+a[i];
    return q;
}
static void verify(Spu seed,U code,unsigned dst,Q expected,U next,bool reject=false){
    const U cia=seed.pc;
    seed.local.write(cia,4,code);
    auto want=seed.gpr;
    if(!reject)want[dst]=expected;
    for(bool single:{false,true}){
        auto s=seed;
        const auto res=single?s.step():s.run(1);
        const auto why=reject?Stop::unsupported:single?Stop::running:Stop::budget;
        const U n=reject?0:1,pc=reject?cia:next;
        if(res.reason!=why||res.retired!=n||s.pc!=pc||s.gpr!=want||
           s.floating_status()!=seed.floating_status()||
           res.pc!=(why==Stop::budget?next:cia)||res.opcode!=(why==Stop::budget?0:code))
            throw std::runtime_error("SPU AH/BISL full-state mismatch");
        for(unsigned j=0;j<s.local.size();j+=4)
            if(s.local.read(j,4)!=seed.local.read(j,4))throw std::runtime_error("SPU AH/BISL modified local store");
    }
}
static Spu seeded(unsigned size){
    Spu s;s.local=Memory(size);
    for(unsigned i=0;i<size;i+=4)s.local.write(i,4,0xdedcba97u+7u*i);
    for(unsigned n=0;n<128;++n)for(unsigned j=0;j<4;++j)
        s.gpr[n][j]=0x12345678u*n+0x9abcdef0u*j;
    s.gpr[7]={0x0f07,0x3f07,0x3f07,0x0f07};
    s.pc=0;s.local.write(0,4,0x77400380u); // FSCRWR
    if(s.step().reason!=Stop::running||s.floating_status()!=s.gpr[7])throw std::runtime_error("status setup");
    return s;
}
static void ah(Spu s,unsigned a,unsigned b,unsigned d){
    const H x=halves(s.gpr[a]),y=halves(s.gpr[b]);
    H sum{};
    for(unsigned i=0;i<sum.size();++i)
        sum[i]=static_cast<std::uint16_t>((unsigned(x[i])+y[i])%65536u);
    verify(s,rr(0x0c8,d,a,b),d,pack(sum),(s.pc+4)%Spu::local_size);
    ++ah_cases;
}
static void bisl(Spu s,unsigned a,unsigned d,U address){
    s.gpr[a]={address,0x13572468u,0xa5a5a5a5u,0xdeadbeefu};
    const U target=(address%Spu::local_size)/4*4,
            link=(s.pc+4)%Spu::local_size;
    verify(s,rr(0x1a9,d,a,0),d,{link,0,0,0},target);
    ++bisl_cases;
}
int main()try{
    auto seed=seeded(64);
    constexpr H edge{0,1,2,0x7fff,0x8000,0x8001,0xfffe,0xffff};
    // Exhaust every possible unsigned halfword, with different cross-lane
    // operand families including positive carry, sign transitions and max.
    for(unsigned n=0;n<65536;++n){
        auto s=seed;
        H a{},b{};
        for(unsigned k=0;k<8;++k){a[k]=static_cast<std::uint16_t>(n+k*8191u);b[k]=edge[(n+k)%8];}
        s.gpr[76]=pack(a);s.gpr[77]=pack(b);
        const unsigned d=n%3==0?76u:n%3==1?77u:3u;
        ah(s,76,77,d);
    }
    for(unsigned x=0;x<8;++x)for(unsigned y=0;y<8;++y)for(unsigned alias=0;alias<5;++alias){
        auto s=seed;unsigned a=76,b=77,d=3;
        if(alias==1)d=a;
        if(alias==2)d=b;
        if(alias==3)b=a;
        if(alias==4)b=d=a;
        H u{},v{};
        for(unsigned k=0;k<8;++k){u[k]=edge[(x+k)%8];v[k]=edge[(y+7-k)%8];}
        s.gpr[a]=pack(u);s.gpr[b]=pack(v);
        ah(s,a,b,d);
    }
    // Ordinary BISL: all discarded address bits 0..3, high-address wrap,
    // preserved nonpreferred data, every destination class, and PC wrap.
    for(unsigned n=0;n<128;++n)for(unsigned low=0;low<4;++low){
        auto s=seed;s.pc=(n%16)*4;
        const unsigned a=n,d=(n+37)%128;
        const U addr=0xfabc0000u+n*0x804u+low;
        bisl(s,a,d,addr);bisl(s,a,a,addr);
    }
    auto full=seeded(Spu::local_size);
    for(U pc:{0u,4u,0x3fff8u,0x3fffcu})for(U target:{0u,1u,2u,3u,0x3fffcu,0x3ffffu,0x40000u,0xffffffffu}){
        full.pc=pc;bisl(full,3,0,target);bisl(full,127,127,target);
    }
    // All nonzero control fields (D, E, both, reserved). No change of
    // architectural state, PC or LS; no unsupported interrupt approximation.
    for(U ctrl=1;ctrl<128;++ctrl){
        auto s=seed;
        verify(s,rr(0x1a9,76,76,ctrl),76,s.gpr[76],s.pc,true);
        ++rejections;
    }
    std::cout<<"SPU AH: "<<ah_cases<<" full-state cases passed; all halfwords, carries, aliases\n";
    std::cout<<"SPU BISL: "<<bisl_cases<<" full-state cases passed; aliases, wrap, "<<rejections<<" rejected control fields\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
