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
Bytes common(unsigned n,unsigned salt){
    Bytes b;b.reserve(n+8);
    for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(1+(i*59+salt*13+i/11)%255));
    return b;
}
class Oracle{
    Spu base;
    Bytes image;
public:
    unsigned cases=0,neg=0,equal=0,pos=0,lo=32768,hi=0;
    explicit Oracle(const Bytes& binary):image(size){
        std::uint32_t pattern=0x70e53a6;
        for(auto& x:image){pattern=1664525u*pattern+1013904223u;x=static_cast<std::uint8_t>(pattern>>24);}
        base.local.copy(0,image);auto e=load_spu_elf(binary,base.local);
        if(!e || e.entry!=0x100)throw std::runtime_error("ELF mismatch");
        base.pc=e.entry;
        for(unsigned i=0;i<128;++i)base.gpr[i]={0xaf523u*i,0x9876351u+i,~(i*i),0xfa110341u-i};
        base.gpr[1]={0x3e000,0,0,0};
        for(unsigned i=0;i<size;++i)image[i]=static_cast<std::uint8_t>(base.local.read(i,1));
    }
    void run(unsigned p,unsigned q,const Bytes& a,const Bytes& b,int target){
        if(!p||!q||p>=size||q>=size||a.size()>size-p||b.size()>size-q)throw std::logic_error("outside LS");
        Spu s=base;Bytes expected=image;
        auto raw=[&](unsigned at,const Bytes& data){
            if(data.empty())return;
            s.local.copy(at,data);std::copy(data.begin(),data.end(),expected.begin()+at);
        };
        auto arg=[&](unsigned at,unsigned v){
            raw(at,{static_cast<std::uint8_t>(v>>24),static_cast<std::uint8_t>(v>>16),
                    static_cast<std::uint8_t>(v>>8),static_cast<std::uint8_t>(v)});
        };
        arg(0x3000,p);arg(0x3010,q);raw(p,a);raw(q,b);
        // Gold is the sign of the first unsigned-byte mismatch (or zero at first shared NUL).
        int ref=0;
        for(unsigned i=0;;++i){
            if(i>=size-p || i>=size-q)throw std::logic_error("unterminated oracle");
            const auto x=expected[p+i],y=expected[q+i];
            if(x!=y){ref=x>y?1:-1;break;}if(!x)break;
        }
        if(ref!=target)throw std::logic_error("test-case setup disagrees with byte oracle");
        const auto r=s.run(32768);
        auto fail=[&](const char* reason,unsigned where){
            std::cerr<<reason<<" p="<<p<<" q="<<q<<" expected sign="<<ref<<" returned bits="<<s.gpr[3][0]
                     <<" where="<<where<<" pc="<<r.pc<<" word="<<r.opcode<<" retired="<<r.retired<<'\n';
            throw std::runtime_error("strcmp guest mismatch");
        };
        const auto v=s.gpr[3][0];const auto sign=!v?0:v&0x80000000u?-1:1;
        if(r.reason!=Stop::signal || r.detail!=0x2123 || r.pc!=0x10c || sign!=ref)fail("result",0);
        if(s.gpr[1]!=base.gpr[1])fail("stack",1);
        for(unsigned i=80;i<128;++i)if(s.gpr[i]!=base.gpr[i])fail("callee-preserved",i);
        for(unsigned i=0;i<size;i+=4){
            const auto w=(std::uint32_t{expected[i]}<<24)|(std::uint32_t{expected[i+1]}<<16)|
                         (std::uint32_t{expected[i+2]}<<8)|expected[i+3];
            std::uint32_t got=0;if(!s.local.fetch32(i,got) || got!=w)fail("unexpected LS change",i);
        }
        if(sign<0)++neg;else if(sign>0)++pos;else ++equal;
        ++cases;lo=std::min(lo,static_cast<unsigned>(r.retired));hi=std::max(hi,static_cast<unsigned>(r.retired));
    }
    void ordinary(unsigned p,unsigned q,unsigned prefix,unsigned salt,unsigned kind){
        auto a=common(prefix,salt),b=a;
        // Put stronger, opposite differences after the deciding byte and garbage after the NUL.
        constexpr std::array<std::uint8_t,5> av={0x80,0x7f,0,0,0xff}, bv={0x7f,0x80,0,0xff,0};
        constexpr std::array<int,5> signs={1,-1,0,-1,1};
        a.insert(a.end(),{av[kind],0x01,0,0xa0,0,0xf1});
        b.insert(b.end(),{bv[kind],0xff,0,0xb7,0x1f,0});
        run(p,q,a,b,signs[kind]);
    }
};
}
int main(int argc,char** argv) try {
    if(argc!=2)return 2;
    std::ifstream in(argv[1],std::ios::binary|std::ios::ate);auto length=in.tellg();
    if(!in || length<52 || length>1024*1024)return 2;
    in.seekg(0);Bytes elf(static_cast<std::size_t>(length));if(!in.read(reinterpret_cast<char*>(elf.data()),length))return 2;
    Oracle q(elf);
    for(unsigned a=0;a<16;++a)for(unsigned b=0;b<16;++b)
        for(unsigned n:{0u,1u,7u,15u,16u,31u,32u,63u})for(unsigned k=0;k<5;++k)
            q.ordinary(0x8020+a,0x12020+b,n,a+17*b+31*n,k);
    for(unsigned n:{64u,127u,128u,255u,257u,511u,1023u,4095u})
        for(unsigned k=0;k<5;++k)q.ordinary(0x7043,0x11009,n,n,k);
    // Identical and overlapping read-only strings are legal. Do not initialize the alias twice.
    for(unsigned off=0;off<16;++off){
        auto s=common(73+off,off);s.push_back(0);
        q.run(0x8420+off,0x8420+off,s,{},0);
        q.run(0x8420+off,0x8422+off,{0x80,0x21,0x80,0x21,0},{},1);
        q.run(0x8422+off,0x8420+off,{},{0x80,0x21,0x80,0x21,0},-1);
    }
    // Both operands have accessible C terminators even when one terminator is the last LS byte.
    for(unsigned n=0;n<64;++n){
        auto a=common(n,n);a.push_back(0);auto b=a;
        unsigned top=size-1-n;
        q.run(top,0x7007,a,b,0);q.run(0x7009,top,a,b,0);
        if(n){b[n-1]=0;q.run(top,0x7007,a,b,1);q.run(0x7009,top,b,a,-1);}
    }
    q.run(1,0x7311,{0x80,0},{0x7f,0},1);q.run(0x7311,1,{0},{0},0);
    std::cout<<q.cases<<" strcmp cases: negative="<<q.neg<<" equal="<<q.equal<<" positive="<<q.pos
             <<"; all 256 alignment pairs, unsigned/high bytes, aliases and NUL/LS edges, full LS/ABI; retired "
             <<q.lo<<".."<<q.hi<<'\n';
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
