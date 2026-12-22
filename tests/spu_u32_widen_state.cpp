#include "cellseed/spu_elf.hpp"
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace cellseed;
namespace {
using Q=Spu::Quad;using Bytes=std::vector<std::uint8_t>;
constexpr unsigned size=Spu::local_size,args=0x3000,result=0x3020;
std::uint64_t binary64(std::uint32_t x){
    // Mathematical bit encoding; no host floating-point conversion, SPU shifts or CLZ helper.
    if(!x)return 0;
    std::uint64_t leading=1;unsigned exp=0;
    while(leading*2<=x){leading*=2;++exp;}
    return ((std::uint64_t{exp}+1023u)<<52) | ((std::uint64_t{x}-leading)*(std::uint64_t{1}<<(52-exp)));
}
void bigquad(Bytes& bytes,unsigned addr,const Q& q){
    for(auto w:q)for(int n=24;n>=0;n-=8)bytes[addr++]=static_cast<std::uint8_t>(w>>n);
}
class Oracle{
    Spu base;
    Bytes image;
public:
    unsigned cases=0;
    explicit Oracle(const Bytes& binary):image(size){
        std::uint32_t p=0x4de34;
        for(auto& x:image){p=p*1664525u+1013904223u;x=static_cast<std::uint8_t>(p>>24);}
        base.local.copy(0,image);auto e=load_spu_elf(binary,base.local);
        if(!e || e.entry!=0x100)throw std::runtime_error("ELF mismatch");
        base.pc=e.entry;
        for(unsigned i=0;i<128;++i)base.gpr[i]={0x1503adc2u*i,~(0x1347u*i),0xca11ee23u+i,0xa0e3c2u^i};
        base.gpr[1]={0x3e000,0,0,0};
        for(unsigned i=0;i<size;++i)image[i]=static_cast<std::uint8_t>(base.local.read(i,1));
    }
    void run(const Q& input){
        Spu s=base;Bytes expected=image;bigquad(expected,args,input);
        for(unsigned i=0;i<4;++i)s.local.write(args+4*i,4,input[i]);
        const auto top=binary64(input[0]),bottom=binary64(input[1]);
        // Only preferred doubleword is scalar C ABI. Nonpreferred bits are checked as properties
        // of these specific GCC-emitted instruction sequences, not required of other compilers.
        const Q want={static_cast<std::uint32_t>(top>>32),static_cast<std::uint32_t>(top),
                      static_cast<std::uint32_t>(bottom>>32),static_cast<std::uint32_t>(bottom)};
        bigquad(expected,result,want);
        const auto r=s.run(128);
        auto fail=[&](const char* reason,unsigned pos){
            std::cerr<<reason<<" x="<<input[0]<<" y="<<input[1]<<" where="<<pos<<" pc="<<r.pc<<" word="<<r.opcode
                     <<" retired="<<r.retired<<'\n';throw std::runtime_error("uint32 widening mismatch");
        };
        if(r.reason!=Stop::signal || r.detail!=0x2123 || r.pc!=0x10c || s.gpr[3]!=want)fail("return bits",3);
        if(s.gpr[1]!=base.gpr[1])fail("stack",1);
        for(unsigned i=80;i<128;++i)if(s.gpr[i]!=base.gpr[i])fail("callee-preserved",i);
        // Includes exact memory representation at result, adjacent guards, input, and code.
        for(unsigned i=0;i<size;i+=4){
            const auto v=(std::uint32_t{expected[i]}<<24)|(std::uint32_t{expected[i+1]}<<16)|
                         (std::uint32_t{expected[i+2]}<<8)|expected[i+3];
            std::uint32_t got=0;if(!s.local.fetch32(i,got) || got!=v)fail("LS image",i);
        }
        ++cases;
    }
};
}
int main(int argc,char** argv) try {
    if(argc!=2)return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);auto length=in.tellg();
    if(!in || length<52 || length>1024*1024)return 2;
    Bytes elf(static_cast<std::size_t>(length));in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(elf.data()),length))return 2;
    Oracle q(elf);
    // Independently known exact encodings on both sides of the binary32 integer-precision boundary.
    if(binary64(0)!=0 || binary64(1)!=0x3ff0000000000000ull || binary64(0x01000001)!=0x4170000010000000ull ||
       binary64(0x80000001)!=0x41e0000000200000ull || binary64(0xffffffff)!=0x41efffffffe00000ull)return 2;
    q.run({0xffffffff,0x80000001,0x01234567,0xdeadbeef});
    for(unsigned b=0;b<32;++b){
        auto v=1u<<b;
        for(auto x:{v-1,v,v+1,~v})for(auto y:{0u,1u,v-1,v+1,0xffffffffu})
            q.run({x,y,~x,~y});
    }
    for(unsigned i=0;i<512;++i)q.run({i,i<<23,0,0xffffffffu});
    std::uint32_t p=0x81d0afc7u;
    auto next=[&](){p=p*1664525u+1013904223u;return p;};
    for(unsigned i=0;i<4096;++i)q.run({next(),next(),next(),next()});
    // Same preferred input while every distracting lane changes.
    for(unsigned i=0;i<256;++i)q.run({0x01000001u,next(),next(),next()});
    std::cout<<q.cases<<" exact u32 widening calls; preferred/observed companion result bits, all exponent bands, "
             <<"boundary and pseudorandom values; complete LS and return/ABI checks\n";
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
