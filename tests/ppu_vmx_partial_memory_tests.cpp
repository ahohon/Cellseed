#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
using Byte=std::uint8_t;
using V=Ppu::Vector;
std::uint64_t checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x "\n";std::abort();}}while(false)
struct Op{unsigned xo;bool store,right;};
constexpr std::array<Op,8> ops{{{519,false,false},{551,false,true},{775,false,false},{807,false,true},
                                {647,true,false},{679,true,true},{903,true,false},{935,true,true}}};
Ppu initial(unsigned salt){
    Ppu p;p.pc=4;p.lr=0x1020304050607080ull;p.ctr=0xaf9078563412abcdull;
    p.cr=0x76543210;p.xer=0xe000007f;p.fpscr=0x54124321;p.vscr=0x10001;
    if(salt&1)CHECK(p.enable_mfocrf_defined_mask());
    if(salt&2)CHECK(p.enable_analytical_vrefp());
    if(salt&4)CHECK(p.enable_analytical_vrsqrte());
    for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234567887654321ull*(i+1);p.fpr[i]=~p.gpr[i];
        for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<Byte>(i*31+j*19+salt);}
    return p;
}
bool same(const Ppu& a,const Ppu& b){
    return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.pc==b.pc&&a.lr==b.lr&&a.ctr==b.ctr&&a.cr==b.cr&&a.xer==b.xer&&a.fpscr==b.fpscr&&
        a.mfocrf_defined_mask_enabled()==b.mfocrf_defined_mask_enabled()&&a.mfocrf_pending()==b.mfocrf_pending()&&
        a.mfocrf_undefined_representative_used()==b.mfocrf_undefined_representative_used()&&
        a.analytical_vrefp_enabled()==b.analytical_vrefp_enabled()&&a.uncalibrated_vrefp_used()==b.uncalibrated_vrefp_used()&&
        a.analytical_vrsqrte_enabled()==b.analytical_vrsqrte_enabled()&&a.uncalibrated_vrsqrte_used()==b.uncalibrated_vrsqrte_used();
}
unsigned word(Op op,unsigned d,unsigned a,unsigned b,bool rc=false){return (31u<<26)|(d<<21)|(a<<16)|(b<<11)|(op.xo<<1)|unsigned(rc);}
// Independent byte oracle walks a complete addressed quadword in memory order.
// A selected byte before EA belongs to a right operation, at/after EA to left.
// The corresponding vector lane is (byte EA-relative address) modulo 16.
void reference(Op op,U ea,unsigned d,Ppu& p,std::array<Byte,96>& bytes){
    V result{};
    for(U addr=ea-(ea%16);addr!=ea-(ea%16)+16;++addr){
        if(op.right!=(addr<ea))continue;
        const auto lane=(addr+16-(ea%16))%16;
        if(op.store)bytes[addr]=p.vr[d][lane];else result[lane]=bytes[addr];
    }
    if(!op.store)p.vr[d]=result;
    p.pc+=4;
}
void run(const Ppu& old,const Ppu& want,const Memory& input,const std::array<Byte,96>& bytes,unsigned opcode,Stop reason){
    for(bool single:{false,true}){
        auto p=old;auto m=input;const auto r=single?p.step(m):p.run(m,1);
        const bool ok=reason==Stop::running;
        CHECK(r.reason==(ok&&!single?Stop::budget:reason));
        CHECK(r.retired==unsigned(ok));CHECK(r.pc==(ok&&!single?8u:4u));CHECK(r.opcode==(ok&&!single?0u:opcode));
        CHECK(same(p,want));
        for(unsigned i=0;i<bytes.size();++i)CHECK(m.read(i,1)==bytes[i]);
    }
}
int main(){
    std::uint64_t valid=0,reserved=0,faults=0,empty=0;
    for(auto op:ops)for(unsigned a=0;a<32;++a)for(unsigned b=0;b<32;++b)for(unsigned sh=0;sh<16;++sh){
        // RA==RB in a nonzero register can produce even addresses only.
        if(a&&a==b&&(sh&1))continue;
        const unsigned d=(a+b+sh)%32;const U ea=32u+sh;
        auto p=initial(sh);if(!a)p.gpr[b]=ea;else if(a==b)p.gpr[a]=ea/2;else {p.gpr[a]=UINT64_MAX-31;p.gpr[b]=ea+32;}
        Memory m(96);for(unsigned i=0;i<m.size();++i)m.write(i,1,(i*17u+sh*3u)^0xa5u);
        auto opcode=word(op,d,a,b);m.write(4,4,opcode);std::array<Byte,96> bytes{};
        for(unsigned i=0;i<bytes.size();++i)bytes[i]=static_cast<Byte>(m.read(i,1));
        auto want=p;reference(op,ea,d,want,bytes);run(p,want,m,bytes,opcode,Stop::running);++valid;
        // Reserved final encoding bit rejects before touching state or memory.
        if(sh==0 || sh==14){opcode|=1;m.write(4,4,opcode);for(unsigned i=0;i<bytes.size();++i)bytes[i]=static_cast<Byte>(m.read(i,1));
            run(p,p,m,bytes,opcode,Stop::unsupported);++reserved;}
    }
    // Deliberately partial backing: a short region can contain only the
    // selected half, and full-span failure must occur before any store byte.
    for(auto op:ops)for(U ea:std::array<U,7>{96,97,111,UINT64_MAX-15,UINT64_MAX-2,UINT64_MAX,0x100000000ull}){
        auto p=initial(7);p.gpr[9]=ea;const auto opcode=word(op,7,0,9);Memory m(96);m.write(4,4,opcode);
        for(unsigned i=16;i<96;++i)m.write(i,1,i^0xab);
        std::array<Byte,96> bytes{};for(unsigned i=0;i<bytes.size();++i)bytes[i]=static_cast<Byte>(m.read(i,1));
        auto want=p;const bool is_empty=op.right&&ea%16==0;
        if(is_empty){want.pc+=4;if(!op.store)want.vr[7]={};++empty;}else ++faults;
        run(p,want,m,bytes,opcode,is_empty?Stop::running:Stop::memory);
        m.write(4,4,opcode|1u);for(unsigned i=0;i<bytes.size();++i)bytes[i]=static_cast<Byte>(m.read(i,1));
        run(p,p,m,bytes,opcode|1u,Stop::unsupported);++reserved;
    }
    // Writable sparse spans and a read-only sparse destination preserve the
    // existing private-memory permissions. No partial byte on rejection.
    for(auto op:ops)for(bool writable:{false,true})for(unsigned sh=0;sh<16;++sh){
        constexpr U base=0x10000000u;
        std::vector<Byte> source(16);for(unsigned i=0;i<16;++i)source[i]=static_cast<Byte>(0x40+i);
        Memory m(16);CHECK(m.install_sparse_image({{static_cast<std::uint32_t>(base),writable,source}}));
        auto p=initial(0);p.gpr[5]=base+sh;const auto opcode=word(op,3,0,5);m.write(4,4,opcode);
        auto want=p;auto expected=source;V out{};
        const bool refuse=op.store&&!writable&&(!op.right||sh);
        if(!refuse){want.pc+=4;for(unsigned i=0;i<16;++i)if((i<sh)==op.right){auto lane=(i+16-sh)%16;
            if(op.store)expected[i]=p.vr[3][lane];else out[lane]=source[i];}if(!op.store)want.vr[3]=out;}
        for(bool single:{false,true}){auto c=p;auto copy=m;const auto r=single?c.step(copy):c.run(copy,1);
            CHECK(r.reason==(refuse?Stop::memory:single?Stop::running:Stop::budget));CHECK(r.retired==unsigned(!refuse));CHECK(same(c,want));
            CHECK(copy.read(4,4)==opcode);for(unsigned i=0;i<16;++i)CHECK(copy.read(base+i,1)==expected[i]);}
    }
    // Partial backed flat memory: LVRX can read the prefix without requiring
    // the whole quadword. LVLX must fail before changing the source/dest.
    for(auto op:ops){Memory m(83);auto p=initial(4);p.gpr[8]=83;const auto opcode=word(op,2,0,8);m.write(4,4,opcode);
        for(unsigned i=80;i<83;++i)m.write(i,1,i);
        auto c=p;const auto r=c.step(m);
        if(op.right){CHECK(r.reason==Stop::running&&r.retired==1);p.pc+=4;
            if(!op.store){p.vr[2]={};for(unsigned i=0;i<3;++i)p.vr[2][13+i]=static_cast<Byte>(80+i);}}
        else CHECK(r.reason==Stop::memory&&r.retired==0);
        CHECK(same(c,p));for(unsigned i=0;i<3;++i)CHECK(m.read(80+i,1)==(op.right&&op.store?p.vr[2][13+i]:80+i));}
    std::cout<<"PPU Cell partial vector memory "<<valid<<" valid, "<<reserved<<" reserved, "<<faults<<" atomic faults, "<<empty<<" empty right, 256 sparse, 8 short backing; "<<checks<<" full-state/memory checks PASS\n";
}
