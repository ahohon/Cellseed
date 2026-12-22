#include "cellseed/spu_elf.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace cellseed;
namespace {
constexpr unsigned size=Spu::local_size;
using Bytes=std::vector<std::uint8_t>;
class Oracle {
    Spu base;
    Bytes image;
public:
    unsigned cases=0,least=65536,most=0;
    explicit Oracle(const Bytes& binary):image(size) {
        std::uint32_t pattern=73;
        for(auto& x:image){pattern=1664525u*pattern+1013904223u;x=static_cast<std::uint8_t>(pattern>>24);}
        base.local.copy(0,image);auto e=load_spu_elf(binary,base.local);
        if(!e || e.entry!=0x100)throw std::runtime_error("ELF entry mismatch");
        base.pc=e.entry;
        for(unsigned i=0;i<128;++i)base.gpr[i]={0x98760u^i,0x79dacu*i,~(3u*i),0x80000000u+i};
        base.gpr[1]={0x3e000,0,0,0};
        for(unsigned i=0;i<size;++i)image[i]=static_cast<std::uint8_t>(base.local.read(i,1));
    }
    void verify(unsigned ptr,unsigned span,unsigned nul,unsigned seed) {
        if(!ptr || ptr>=size || span>=size-ptr || nul>span)throw std::logic_error("outside valid C string case");
        Spu s=base;Bytes expected=image;
        auto put=[&](unsigned addr,std::uint8_t v){expected[addr]=v;s.local.write(addr,1,v);};
        // Prefix is in the first fetched quad but outside the string; deliberately include zeros.
        for(unsigned a=ptr&~15u;a<ptr;++a)put(a,static_cast<std::uint8_t>((seed%3 && (a+seed)%3)?0xf1:0));
        for(unsigned i=0;i<=span;++i){
            unsigned col=(i+seed)%7;
            unsigned v=col==0?0xff:col==1?0x80:col==2?1:1+((97*i+13*seed+i/3)%255);
            put(ptr+i,static_cast<std::uint8_t>(v));
        }
        put(ptr+nul,0);
        // Add other valid terminators *after* the first; later ones must never affect the answer.
        for(unsigned i=nul+1;i<=span;i+=1+seed%5)put(ptr+i,0);
        constexpr unsigned args=0x3000;
        for(unsigned i=0;i<4;++i)put(args+i,static_cast<std::uint8_t>(ptr>>(24-8*i)));
        const auto first=std::find(expected.begin()+ptr,expected.end(),0);
        if(first==expected.end())throw std::logic_error("invalid setup: unterminated");
        const auto want=static_cast<std::uint32_t>(first-(expected.begin()+ptr));
        if(want!=nul)throw std::logic_error("oracle setup conflict");
        const auto r=s.run(32768);
        auto fail=[&](const char* reason,unsigned pos){
            std::cerr<<reason<<" ptr="<<ptr<<" span="<<span<<" expected="<<want<<" got="<<s.gpr[3][0]
                     <<" address/register="<<pos<<" pc="<<r.pc<<" word="<<r.opcode<<" retired="<<r.retired<<'\n';
            throw std::runtime_error("strlen guest mismatch");
        };
        if(r.reason!=Stop::signal || r.detail!=0x2123 || r.pc!=0x108 || s.gpr[3][0]!=want)fail("return/value",0);
        if(s.gpr[1]!=base.gpr[1])fail("stack",1);
        for(unsigned i=80;i<128;++i)if(s.gpr[i]!=base.gpr[i])fail("callee-preserved",i);
        for(unsigned i=0;i<size;i+=4){
            auto w=(std::uint32_t{expected[i]}<<24)|(std::uint32_t{expected[i+1]}<<16)|
                   (std::uint32_t{expected[i+2]}<<8)|expected[i+3];
            std::uint32_t got=0;if(!s.local.fetch32(i,got) || got!=w)fail("unexpected memory write",i);
        }
        least=std::min(least,static_cast<unsigned>(r.retired));
        most=std::max(most,static_cast<unsigned>(r.retired));++cases;
    }
};
}
int main(int argc,char** argv) try {
    if(argc!=2)return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);auto length=in.tellg();
    if(!in || length<52 || length>1024*1024)return 2;
    in.seekg(0);Bytes elf(static_cast<std::size_t>(length));if(!in.read(reinterpret_cast<char*>(elf.data()),length))return 2;
    Oracle q(elf);
    // Every first-NUL offset 0..255 at every string alignment; extra NULs follow.
    for(unsigned off=0;off<16;++off)for(unsigned n=0;n<256;++n)q.verify(0x9000+off,n+23,n,n+off);
    for(unsigned off=0;off<16;++off)for(unsigned n:{256u,257u,511u,512u,1023u,4095u})
        q.verify(0x9000+off,n+33,n,7+n+off);
    // Valid terminated ranges; only byte(s) in the final LS quad, or NUL at physical end.
    for(unsigned n=0;n<64;++n)q.verify(size-1-n,n,n,n+1);
    for(unsigned off=0;off<16;++off)for(unsigned n:{0u,1u,7u,19u,31u})q.verify(1+off,n+2,n,off+n);
    std::cout<<q.cases<<" terminated strlen cases; all 16 alignments x lengths 0..255, "
             <<"prefix/multiple NULs, high bytes, lengths through 4095 and LS edges, full LS/ABI; retired range "
             <<q.least<<".."<<q.most<<'\n';
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
