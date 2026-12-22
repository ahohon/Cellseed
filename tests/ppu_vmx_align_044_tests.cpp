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





void alignment(){
    std::mt19937 rng(44037);
    constexpr std::array<std::uint8_t,32> selectors{
        0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,
        16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
    constexpr unsigned right_start[]={16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1};
    for(unsigned xo:{6u,38u})for(unsigned a=0;a<32;++a)for(unsigned b=0;b<32;++b)
      for(unsigned sh=0;sh<16;++sh){
        auto p=initial(rng,sh*32+a),want=p;
        const unsigned d=(a+b+sh)%32;
        // Deliberate 64-bit effective-address wrap, high/noncanonical/unmapped
        // addresses and unaligned inputs, RA=0 versus RB=0 register semantics.
        if(sh%2==0){
            p.gpr[a]=UINT64_MAX;
            p.gpr[b]=sh+1;
        }else{
            p.gpr[a]=(p.gpr[a]&~U{15})|15u;
            p.gpr[b]=(p.gpr[b]&~U{15})|((sh+1u)%16u);
        }
        want=p;
        const unsigned nibble=static_cast<unsigned>(((a?p.gpr[a]%16u:0u)+p.gpr[b]%16u)%16u);
        const unsigned start=xo==6?nibble:right_start[nibble];
        for(unsigned j=0;j<16;++j)want.vr[d][j]=selectors[start+j];
        const unsigned op=(31u<<26)|(d<<21)|(a<<16)|(b<<11)|(xo<<1);
        run(p,want,op);
        run(p,p,op|1u,Stop::unsupported); // reserved bit
    }
    std::cout<<"PPU VMX alignment masks: "<<cases<<" cases passed (32768 reserved, no guest memory access, complete state)\n";
}
}
int main(){try{alignment();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
