#include "cellseed/cpu.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <iostream>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<__LINE__<<": " #x " check "<<std::dec<<checks<<"\n";std::abort();}}while(false)
bool architectural(const Ppu& a,const Ppu& b){return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.fpscr==b.fpscr&&a.cr==b.cr&&a.xer==b.xer&&a.lr==b.lr&&a.ctr==b.ctr&&a.pc==b.pc;}
bool same(const Ppu& a,const Ppu& b){return architectural(a,b)&&a.mfocrf_defined_mask_enabled()==b.mfocrf_defined_mask_enabled()&&a.mfocrf_undefined_representative_used()==b.mfocrf_undefined_representative_used()&&a.mfocrf_pending()==b.mfocrf_pending()&&a.analytical_vrsqrte_enabled()==b.analytical_vrsqrte_enabled()&&a.uncalibrated_vrsqrte_used()==b.uncalibrated_vrsqrte_used();}
Ppu initial(bool enable,std::uint32_t cr){Ppu p;p.pc=0;p.lr=123;p.ctr=456;p.xer=0xe000007fu;p.cr=cr;p.fpscr=0x82064000;p.vscr=0x10001u;
    for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234000000000000ull+i;p.fpr[i]=0xabcdaaaaa0000000ull+i;for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<std::uint8_t>(i*31+j*19);}
    CHECK(!p.mfocrf_defined_mask_enabled()&&!p.mfocrf_undefined_representative_used()&&!p.mfocrf_pending());if(enable)CHECK(p.enable_mfocrf_defined_mask()&&!p.enable_mfocrf_defined_mask());return p;}
constexpr std::uint32_t encode(unsigned rt,unsigned fxm,bool model=true){return 31u<<26|rt<<21|unsigned(model)<<20|fxm<<12|19u<<1;}
constexpr std::uint32_t rotate(unsigned r,unsigned a,unsigned sh,unsigned mb,unsigned me,bool rc=false){return 21u<<26|r<<21|a<<16|sh<<11|mb<<6|me<<1|unsigned(rc);}
// Oracle: enumerate architectural output bits and source provenance, not the
// implementation's mask/rotate operations. Wrap form follows the 64-bit
// circular mask as documented and tested by existing RLWINM implementation.
std::pair<bool,U> expected_rotate(std::uint32_t cr,unsigned field,unsigned sh,unsigned mb,unsigned me){
    bool allowed=true;U value=0;
    for(unsigned bit=0;bit<64;++bit){
        const bool selected=mb<=me?(bit>=31-me&&bit<=31-mb):(bit>=31-me||bit<=31-mb);
        if(!selected)continue;
        const auto source=(bit%32+32-sh)%32;
        if(source<field*4||source>=field*4+4)allowed=false;
        if(cr&(1u<<source))value|=U{1}<<bit;
    }
    return {allowed,value};
}
void check_guard(const Memory& m,std::uint32_t op0,std::uint32_t op1){CHECK(m.read(0,4)==op0&&m.read(4,4)==op1&&m.read(8,8)==0x1234567890abcdefull);}
struct Stats{U accepted=0,refused=0;};
void examine(unsigned field,unsigned rt,unsigned sh,unsigned mb,unsigned me,std::uint32_t cr,Stats& stats){
    auto p=initial(true,cr);const auto op0=encode(rt,1u<<field),op1=rotate(rt,rt,sh,mb,me,((rt+sh)&1)!=0);
    Memory m(16);m.write(0,4,op0);m.write(4,4,op1);m.write(8,8,0x1234567890abcdefull);
    auto expected=p;expected.gpr[rt]=cr&(15u<<(field*4));expected.pc=4;
    auto r=p.step(m);CHECK(r.reason==Stop::running&&r.retired==1&&architectural(p,expected)&&p.mfocrf_undefined_representative_used());
    CHECK(p.mfocrf_pending()&&p.mfocrf_pending()->next_pc==4&&p.mfocrf_pending()->target==rt&&p.mfocrf_pending()->defined_mask==(15u<<(field*4)));
    check_guard(m,op0,op1);
    const auto [allowed,value]=expected_rotate(cr,field,sh,mb,me);
    const auto before=p;auto after=p;after.pc=8;after.gpr[rt]=value;
    if(op1&1){const auto cls=(std::bit_cast<std::int64_t>(value)<0?8u:value?4u:2u)|(after.xer>>31);after.cr=(after.cr&0x0fffffffu)|(cls<<28);}
    auto q=p;r=q.run(m,1);
    if(allowed){++stats.accepted;CHECK(r.reason==Stop::budget&&r.retired==1&&architectural(q,after)&&!q.mfocrf_pending()&&q.mfocrf_undefined_representative_used());}
    else{++stats.refused;CHECK(r.reason==Stop::model_limit&&r.retired==0&&same(q,before));}
    check_guard(m,op0,op1);
}
int main(){
    Stats stats;
    for(unsigned f=0;f<8;++f)for(unsigned sh=0;sh<32;++sh)for(unsigned mb=0;mb<32;++mb)for(unsigned me=0;me<32;++me)
        examine(f,(f+sh+mb+me)%32,sh,mb,me,0x91a2b3c4u^(f<<28)^(sh<<16)^(mb<<8)^me,stats);
    // All target registers and all nibble values, exact zero/mixed selected fields.
    for(unsigned f=0;f<8;++f)for(unsigned rt=0;rt<32;++rt)for(unsigned nibble=0;nibble<16;++nibble)
        examine(f,rt,0,28-4*f,31-4*f,(0xf1234567u&~(15u<<(f*4)))|(nibble<<(f*4)),stats);
    U invalid=0;
    for(unsigned mask=0;mask<256;++mask){
        for(unsigned flag=0;flag<3;++flag){
            // Strict profile or invalid one-hot/reserved bit/Rc in enabled profile.
            {
                auto p=initial(flag!=0,0x12345678);const auto w=encode(9,mask)|(flag==1?0x800u:flag==2?1u:0u);
                Memory m(16);m.write(0,4,w);const auto before=p;auto r=p.step(m);CHECK(r.reason==Stop::unsupported&&r.retired==0&&same(p,before));++invalid;
            }
        }
        if(!std::has_single_bit(mask)){auto p=initial(true,0x12345678);Memory m(16);m.write(0,4,encode(9,mask));auto before=p;CHECK(p.step(m).reason==Stop::unsupported&&same(p,before));++invalid;}
    }
    // Prevent any pending undefined operand reaching an unproved instruction
    // (including unrelated work, branch, store, syscall, alias or a different PC).
    const std::array<std::uint32_t,7> bad{0x60000000u,0x44000002u,0x48000004u,0x91200008u,rotate(9,10,1,31,31),rotate(8,9,1,31,31),rotate(9,9,0,0,31)};
    for(auto opcode:bad){auto p=initial(true,0x20000204);Memory m(16);m.write(0,4,encode(9,128));m.write(4,4,opcode);m.write(8,8,0xfedcba9876543210ull);CHECK(p.step(m).reason==Stop::running);const auto before=p;CHECK(p.run(m,2).reason==Stop::model_limit&&same(p,before)&&m.read(8,8)==0xfedcba9876543210ull);++invalid;}
    {auto p=initial(true,0x20000204);Memory m(16);m.write(0,4,encode(9,128));const auto consumer=rotate(9,9,1,31,31);m.write(4,4,consumer);m.write(8,4,consumer);CHECK(p.step(m).reason==Stop::running);p.pc=8;const auto before=p;CHECK(p.step(m).reason==Stop::model_limit&&same(p,before));++invalid;}
    for(bool enable:{false,true}){auto p=initial(enable,0x20000204);Memory m(16);m.write(0,4,encode(9,0,false));auto e=p;e.pc=4;e.gpr[9]=e.cr;CHECK(p.step(m).reason==Stop::running&&same(p,e));}
    // Actual sequence provenance proves selected CR0 bit, not other 60 bits.
    {auto p=initial(true,0x20000204);Memory m(16);m.write(0,4,0x7d380026);m.write(4,4,0x55290ffe);m.write(8,4,0x60000000);CHECK(p.run(m,0).reason==Stop::budget&&!p.mfocrf_pending());CHECK(p.run(m,2).reason==Stop::budget&&p.gpr[9]==0&&p.mfocrf_undefined_representative_used()&&!p.mfocrf_pending());auto copy=p;CHECK(copy.run(m,1).reason==Stop::budget&&copy.mfocrf_undefined_representative_used());}
    std::cout<<"MFOCRF defined-mask continuation "<<stats.accepted<<" proven consumers, "<<stats.refused<<" unproven consumers, "<<invalid<<" invalid/strict controls; "<<checks<<" full-state/memory checks\n";
}
