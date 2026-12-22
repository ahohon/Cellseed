#include "cellseed/spu_elf.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace cellseed;
namespace {
constexpr unsigned size=Spu::local_size,args=0x3000;
using Bytes=std::vector<std::uint8_t>;
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}

class Oracle {
    Spu base;
    Bytes image;
    bool allow_overlap;
    // Independent bytewise model: never calls the guest CPU's shifts/compare/shuffle helpers.
    static void set_arg(Spu& s,Bytes& expected,unsigned a,const Spu::Quad& q) {
        for(auto v:q){
            s.local.write(a,4,v);
            expected[a++]=static_cast<std::uint8_t>(v>>24);
            expected[a++]=static_cast<std::uint8_t>(v>>16);
            expected[a++]=static_cast<std::uint8_t>(v>>8);
            expected[a++]=static_cast<std::uint8_t>(v);
        }
    }
public:
    unsigned cases=0, least=100000, most=0;
    unsigned backward=0,forward=0,same=0,disjoint=0,empty=0;
    explicit Oracle(const Bytes& elf,bool move=false):image(size),allow_overlap(move) {
        std::uint32_t pattern=0x129ec057u;
        for(auto& x:image){pattern=1664525u*pattern+1013904223u;x=static_cast<std::uint8_t>(pattern>>24);}
        base.local.copy(0,image);
        auto e=load_spu_elf(elf,base.local);require(e && e.entry==0x100,"unexpected ELF entry");
        base.pc=e.entry;
        for(unsigned i=0;i<128;++i)base.gpr[i]={0x54000u+i,0x21734u*i,~(i*i),0xfa031076u^i};
        // Sensible SPU stack and back-chain slot. This leaf function needs no stack memory.
        base.gpr[1]={0x3e000,0,0,0};
        for(unsigned i=0;i<size;++i)image[i]=static_cast<std::uint8_t>(base.local.read(i,1));
    }
    void verify(unsigned dst,unsigned src,unsigned n) {
        if(!src || !dst || src>=size || dst>=size || n>size-src || n>size-dst ||
            (!allow_overlap && n && !(dst+n<=src || src+n<=dst)))throw std::logic_error("outside copy test domain");
        if(!n)++empty;else if(dst==src)++same;else if(dst+n<=src || src+n<=dst)++disjoint;
        else if(dst>src)++backward;else ++forward;
        Spu s=base;Bytes expected=image;
        const Spu::Quad ptr={dst,0xaabbccddu,0x81,0};
        set_arg(s,expected,args,ptr);
        set_arg(s,expected,args+16,{src,0xfedc04a5u,0x90de3377,0x0144});
        set_arg(s,expected,args+32,{n,0x80e0f0f0u,0x11111111,0xf17e});
        // Preserve the complete original byte sequence before modifying any destination.
        // This is the specification's temporary buffer, not the guest's choice of direction.
        const Bytes snapshot(expected.begin()+src,expected.begin()+src+n);
        std::copy(snapshot.begin(),snapshot.end(),expected.begin()+dst);
        const auto result=s.run(8192);
        auto fail=[&](const char* why,unsigned address){
            std::cerr<<why<<" src="<<src<<" dst="<<dst<<" n="<<n<<" address="<<address
                     <<" stop="<<name(result.reason)<<" pc="<<result.pc<<" word="<<result.opcode
                     <<" retired="<<result.retired<<'\n';
            throw std::runtime_error("byte-copy case failed");
        };
        if(result.reason!=Stop::signal || result.pc!=0x110 || result.detail!=0x2123)fail("did not return",0);
        if(s.gpr[3]!=ptr || s.gpr[1]!=base.gpr[1])fail("return pointer / stack",0);
        for(unsigned i=80;i<128;++i)if(s.gpr[i]!=base.gpr[i])fail("callee-saved GPR",i);
        // Every word, also the input bytes, both guards, all unrelated memory, and loaded program.
        for(unsigned i=0;i<size;i+=4){
            const auto v=(std::uint32_t{expected[i]}<<24)|(std::uint32_t{expected[i+1]}<<16)|
                         (std::uint32_t{expected[i+2]}<<8)|expected[i+3];
            std::uint32_t got=0;if(!s.local.fetch32(i,got) || got!=v)fail("wrong LS word",i);
        }
        least=std::min(least,static_cast<unsigned>(result.retired));
        most=std::max(most,static_cast<unsigned>(result.retired));++cases;
    }
};
}
int main(int argc,char** argv) try {
    const bool move=argc==3 && std::string_view(argv[2])=="--memmove";
    if(argc!=2 && !move)return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);auto length=in.tellg();
    if(!in || length<52 || length>1024*1024)return 2;
    in.seekg(0);Bytes elf(static_cast<std::size_t>(length));if(!in.read(reinterpret_cast<char*>(elf.data()),length))return 2;
    Oracle q(elf,move);
    if(move){
        q.verify(0x3049,0x3043,173); // Default ABI data: true backward overlap by six bytes.
        // For each pair of low address nibbles, place dst on EITHER side of src.
        // At n>=17 these always overlap; n<17 also exercises adjacency and separation.
        constexpr std::array<unsigned,14> lens={0,1,7,15,16,17,31,32,33,63,64,127,173,511};
        for(unsigned so=0;so<16;++so)for(unsigned d=0;d<16;++d){
            unsigned above=(d+16-so)%16,below=(so+16-d)%16;
            if(!above)above=16;
            if(!below)below=16;
            const auto src=0x9020u+so;
            for(unsigned n:lens){q.verify(src+above,src,n);q.verify(src-below,src,n);}
        }
        // Identical pointers and ranges; even nonempty calls may not change a single byte.
        for(unsigned off=0;off<16;++off)for(unsigned n:lens)q.verify(0x9020+off,0x9020+off,n);
        // Long overlaps differing by one byte (loop-carried dependence), one common byte,
        // edge pointers, and distant nonoverlapping control cases in both address orders.
        for(unsigned n:{3u,17u,31u,127u,511u}){
            const auto lo=1u,hi=size-n;
            for(unsigned gap:{1u,n-1u}){
                if(n<=127){q.verify(lo,lo+gap,n);q.verify(lo+gap,lo,n);}
                q.verify(hi,hi-gap,n);q.verify(hi-gap,hi,n);
            }
            q.verify(0x8034,0x5019,n);q.verify(0x5019,0x8034,n);
        }
        q.verify(size-1,size-1,1);q.verify(size-1,size-1,0);q.verify(1,1,0);
        std::cout<<q.cases<<" memmove cases: "<<q.forward<<" dst<src overlaps, "<<q.backward
                 <<" dst>src overlaps, "<<q.same<<" identical nonempty, "<<q.disjoint<<" disjoint nonempty, "
                 <<q.empty<<" zero length; every case full LS and ABI; retired range "<<q.least<<".."<<q.most<<'\n';
        return 0;
    }
    q.verify(0x5009,0x3043,173); // Actual external ELFs include this nonzero source table.
    constexpr std::array<unsigned,20> lens={0,1,2,7,15,16,17,31,32,33,63,64,127,128,129,173,255,256,257,511};
    for(unsigned so=0;so<16;++so)for(unsigned d=0;d<16;++d)for(unsigned n:lens){
        const bool reversed=(so+d+n)%2!=0;
        q.verify((reversed?0x5000u:0x9000u)+d,(reversed?0x9000u:0x5000u)+so,n);
    }
    // Valid adjacent or one-byte-gap ranges, including pairs sharing an aligned quad.
    for(unsigned n:{1u,3u,7u,15u,16u,17u,31u,32u,63u,128u})for(unsigned off:{1u,5u,15u})for(unsigned gap:{0u,1u}){
        unsigned a=0xc010+off,b=a+n+gap;q.verify(a,b,n);q.verify(b,a,n);
    }
    // Valid byte ranges ending at the physical LS limit or near its beginning; never pass a null pointer.
    for(unsigned n:{0u,1u,7u,16u,173u,511u}){
        unsigned edge=n?size-n:size-1;
        q.verify(edge,0x60b3,n);q.verify(0x60b3,edge,n);
    }
    q.verify(1,0x60b5,31);q.verify(0x60b5,1,31);
    std::cout<<q.cases<<" nonoverlapping memcpy cases; all 256 alignment pairs, adjacent and LS edges, "
             <<"complete LS/return/ABI checks; retired range "<<q.least<<".."<<q.most<<'\n';
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
