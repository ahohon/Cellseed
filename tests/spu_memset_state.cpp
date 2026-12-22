#include "cellseed/spu_elf.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>

using namespace cellseed;
namespace {
constexpr unsigned args=0x3000;
bool verify(const std::vector<std::uint8_t>& elf,unsigned dest,unsigned c,unsigned n,
            unsigned& min_steps,unsigned& max_steps) {
    // Distinct background makes off-target fills visible even when the fill byte is zero.
    static const auto background=[] {
        std::vector<std::uint8_t> v(Spu::local_size);
        for(unsigned i=0;i<v.size();++i)v[i]=static_cast<std::uint8_t>(0x97u+13*i+(i>>5));
        return v;
    }();
    Spu s;s.local.copy(0,background);auto e=load_spu_elf(elf,s.local);
    if(!e || e.entry!=0x100 || dest>=Spu::local_size || n>Spu::local_size-dest)return false;
    s.pc=e.entry;
    auto put=[&](unsigned address,const Spu::Quad& q){
        for(unsigned j=0;j<4;++j)s.local.write(address+4*j,4,q[j]);
    };
    const Spu::Quad pointer={dest,0xfedcba01,0x1a,0x53};
    put(args,pointer);put(args+16,{c,0xdead2211,0xff00cc00,0x45326213});
    put(args+32,{n,0xf120d5e0,0x55555555,0});
    const auto lo=dest>=32?((dest-32)&~15u):0u;
    const auto hi=std::min(Spu::local_size,(dest+n+47)&~15u);
    std::vector<std::uint8_t> window(hi-lo);
    for(unsigned a=lo;a<hi;++a){
        auto v=static_cast<std::uint8_t>(0x65u+a*71u+(a>>4));
        s.local.write(a,1,v);window[a-lo]=v;
    }
    std::fill_n(window.begin()+(dest-lo),n,static_cast<std::uint8_t>(c));
    std::vector<std::uint64_t> all(Spu::local_size/8);
    for(unsigned i=0;i<Spu::local_size;i+=8)all[i/8]=s.local.read(i,8);
    auto r=s.run(4096);
    if(r.reason!=Stop::signal || r.detail!=0x2123 || r.pc!=0x110 || s.gpr[3]!=pointer)return false;
    min_steps=std::min(min_steps,static_cast<unsigned>(r.retired));
    max_steps=std::max(max_steps,static_cast<unsigned>(r.retired));
    for(unsigned a=lo;a<hi;++a)if(s.local.read(a,1)!=window[a-lo])return false;
    for(unsigned i=0;i<Spu::local_size;i+=8){
        if(i>=lo && i<hi)continue; // Entire aligned guard + destination region was compared bytewise.
        if(s.local.read(i,8)!=all[i/8])return false;
    }
    return true;
}
}
int main(int argc,char** argv){
    if(argc!=2)return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);auto length=in.tellg();
    if(!in || length<52 || length>1024*1024)return 2;
    in.seekg(0);std::vector<std::uint8_t> elf(static_cast<std::size_t>(length));
    if(!in.read(reinterpret_cast<char*>(elf.data()),length))return 2;
    constexpr std::array<unsigned,20> lens={0,1,2,7,15,16,17,31,32,63,64,127,128,129,160,173,255,256,257,511};
    constexpr std::array<unsigned,6> fills={0,0xffffffffu,0x1af,0x100,0x80000081u,0x7fffff2b};
    unsigned cases=0,minsteps=4096,maxsteps=0;
    for(unsigned off=0;off<16;++off)for(unsigned i=0;i<lens.size();++i){
        if(!verify(elf,0x5000+off,fills[(off+i)%fills.size()],lens[i],minsteps,maxsteps)){
            std::cerr<<"fill mismatch: offset="<<off<<" length="<<lens[i]<<'\n';return 1;
        }
        ++cases;
    }
    const std::array<std::pair<unsigned,unsigned>,6> edges={{{0x3ffff,1},{0x3ffff,0},
        {0x3fff0,16},{0x3ff03,253},{0x11,31},{0x17,0}}};
    for(auto [dst,n]:edges){
        if(!verify(elf,dst,0x1af,n,minsteps,maxsteps))return 1;
        ++cases;
    }
    std::cout<<cases<<" external memset cases: all 16 alignments, lengths 0..511 (selected), original pointer, low-byte fills and guarded windows; "
             <<cases<<" full-LS final-state comparisons; retired range "<<minsteps<<".."<<maxsteps<<'\n';
}
