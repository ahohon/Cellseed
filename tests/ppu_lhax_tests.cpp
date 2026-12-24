#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
using Byte=std::uint8_t;
std::uint64_t checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
Ppu initial(unsigned salt){Ppu p;p.pc=4;p.lr=0x1020304050607080ull;p.ctr=0xaf9078563412abcdull;
    p.cr=0x76543210;p.xer=0xe000007f;p.fpscr=0x54124321;p.vscr=0x10001;
    if(salt&1)CHECK(p.enable_mfocrf_defined_mask());
    if(salt&2)CHECK(p.enable_analytical_vrefp());
    if(salt&4)CHECK(p.enable_analytical_vrsqrte());
    for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234567887654321ull*(i+1);p.fpr[i]=~p.gpr[i];
        for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<Byte>(i*31+j*19+salt);}return p;}
bool same(const Ppu& a,const Ppu& b){return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.pc==b.pc&&a.lr==b.lr&&a.ctr==b.ctr&&a.cr==b.cr&&a.xer==b.xer&&a.fpscr==b.fpscr&&
    a.mfocrf_defined_mask_enabled()==b.mfocrf_defined_mask_enabled()&&a.mfocrf_pending()==b.mfocrf_pending()&&a.mfocrf_undefined_representative_used()==b.mfocrf_undefined_representative_used()&&
    a.analytical_vrefp_enabled()==b.analytical_vrefp_enabled()&&a.uncalibrated_vrefp_used()==b.uncalibrated_vrefp_used()&&a.analytical_vrsqrte_enabled()==b.analytical_vrsqrte_enabled()&&a.uncalibrated_vrsqrte_used()==b.uncalibrated_vrsqrte_used();}
unsigned encoding(unsigned rt,unsigned ra,unsigned rb,bool flag=false){return (31u<<26)|(rt<<21)|(ra<<16)|(rb<<11)|(343u<<1)|unsigned(flag);}
// Oracle uses signed arithmetic from two independent big-endian bytes;
// it does not reuse emulator sign extension, shifts, or integer decoding.
U ref(Byte hi,Byte lo){const auto signed_hi=(hi>=128?int(hi)-256:int(hi));return static_cast<U>(signed_hi*256+int(lo));}
void run(const Ppu& old,const Ppu& want,const Memory& input,unsigned opcode,Stop reason){
    for(bool single:{false,true}){auto p=old;auto m=input;const auto r=single?p.step(m):p.run(m,1);const bool ok=reason==Stop::running;
        CHECK(r.reason==(ok&&!single?Stop::budget:reason));CHECK(r.retired==unsigned(ok));CHECK(r.pc==(ok&&!single?8u:4u));CHECK(r.opcode==(ok&&!single?0u:opcode));CHECK(same(p,want));
        for(unsigned i=0;i<m.size();++i)CHECK(m.read(i,1)==input.read(i,1));}
}
void valid(unsigned d,unsigned a,unsigned b,unsigned value,unsigned off){
    const U ea=32+off; if(a&&a==b&&(ea%2))return;
    Memory m(64);for(unsigned i=0;i<m.size();++i)m.write(i,1,0x52u^i);m.write(4,4,encoding(d,a,b));
    const auto hi=static_cast<Byte>(value/256u),lo=static_cast<Byte>(value%256u);m.write(ea,1,hi);m.write(ea+1,1,lo);
    auto old=initial(value%8);if(!a)old.gpr[b]=ea;else if(a==b)old.gpr[a]=ea/2;else{old.gpr[a]=UINT64_MAX-31;old.gpr[b]=ea+32;}
    auto want=old;want.gpr[d]=ref(hi,lo);want.pc+=4;
    run(old,want,m,encoding(d,a,b),Stop::running);
}
int main(){U edge_cases=0;constexpr std::array<unsigned,8> values{0,1,0x7fff,0x8000,0xffff,0x8101,0x1234,0xff00};
    for(unsigned d=0;d<32;++d)for(unsigned a=0;a<32;++a)for(unsigned b=0;b<32;++b){
        for(unsigned i=0;i<values.size();++i){unsigned off=i%2;if(a&&a==b&&off)continue;valid(d,a,b,values[i],off);++edge_cases;}
        // Reserved final encoding bit precedes inaccessible memory handling.
        auto old=initial(0);if(a&&a!=b)old.gpr[a]=0;old.gpr[b]=0x100000000ull;
        Memory m(64);const auto opcode=encoding(d,a,b,true);m.write(4,4,opcode);run(old,old,m,opcode,Stop::unsupported);
    }
    for(unsigned half=0;half<65536;++half)valid(25,9,25,half,half%2); // exact authentic destination alias
    U faults=0;for(U bad:std::array<U,6>{63,64,65,0x100000000ull,UINT64_MAX-1,UINT64_MAX})for(unsigned d=0;d<32;++d)for(bool base:{false,true}){
        auto old=initial(3);if(base){old.gpr[1]=UINT64_MAX-15;old.gpr[2]=bad+16;}else old.gpr[2]=bad;
        Memory m(64);const auto opcode=encoding(d,base?1:0,2);m.write(4,4,opcode);run(old,old,m,opcode,Stop::memory);++faults;
    }
    // Exact read-only sparse image semantics through the existing read path.
    for(bool write:{false,true})for(unsigned off=0;off<15;++off){Memory m(16);std::vector<Byte> src(16);for(unsigned i=0;i<16;++i)src[i]=static_cast<Byte>(0xe0+i);
        CHECK(m.install_sparse_image({{0x10000000u,write,src}}));const auto opcode=encoding(25,9,25);m.write(4,4,opcode);
        auto old=initial(off);old.gpr[9]=0x10000000u;old.gpr[25]=off;auto want=old;want.gpr[25]=ref(src[off],src[off+1]);want.pc+=4;
        for(bool single:{false,true}){auto c=old;auto copy=m;const auto r=single?c.step(copy):c.run(copy,1);CHECK(r.reason==(single?Stop::running:Stop::budget));CHECK(r.retired==1&&same(c,want));CHECK(copy.read(4,4)==opcode);for(unsigned i=0;i<16;++i)CHECK(copy.read(0x10000000u+i,1)==src[i]);}}
    std::cout<<"PPU LHAX "<<edge_cases<<" edge/alias cases, 65536 exhaustive halfwords, 32768 reserved, "<<faults<<" atomic faults, 30 sparse read cases; "<<checks<<" full-state/memory checks PASS\n";
}
