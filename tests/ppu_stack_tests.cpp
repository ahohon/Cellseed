#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {
using namespace cellseed;
using U=std::uint64_t;
using W=std::uint32_t;
void check(bool ok, const char* text) { if(!ok) throw std::runtime_error(text); }
bool same(const Ppu& a,const Ppu& b) {
    return a.pc==b.pc && a.lr==b.lr && a.ctr==b.ctr && a.xer==b.xer && a.cr==b.cr && a.gpr==b.gpr;
}
Ppu initial() {
    Ppu p; p.lr=0x5a5a; p.ctr=0xabcd; p.xer=0xe0000063u; p.cr=0x7bacde01u;
    for (unsigned r=0;r!=32;++r) p.gpr[r]=0xfedcba9800001000ull+r;
    return p;
}
// Oracle walks the inclusive, circular IBM-numbered mask endpoints and maps each
// selected destination bit back to the original source bit. No host rotates.
U ref_rotate(U v,unsigned sh,unsigned mb,unsigned last) {
    U result=0;
    for(unsigned bit=mb;;bit=(bit+1)%64) {
        const auto dest=63-bit, source=(dest+64-sh)%64;
        result|=((v>>source)&1u)<<dest;
        if(bit==last) break;
    }
    return result;
}
std::size_t rotate_tests(unsigned kind) {
    constexpr std::array<U,4> patterns{0,~U{0},0x8000000000000001ull,0x1256ed6499ab3e87ull};
    Memory mem(8); mem.write(4,4,0x44000002);
    std::size_t n=0;
    for(unsigned sh=0;sh!=64;++sh) for(unsigned mb=0;mb!=64;++mb) for(bool rc:{false,true})
    for(U v:patterns) for(unsigned target:{3u,5u}) {
        Ppu before=initial(); before.gpr[3]=v; if(sh&1) before.xer&=0x7fffffffu;
        const W word=(30u<<26)|(3u<<21)|(target<<16)|((sh&31u)<<11)|((mb&31u)<<6)|
                     (mb&32u)|(kind<<2)|((sh>>5)<<1)|static_cast<unsigned>(rc);
        mem.write(0,4,word);
        Ppu want=before; auto result=kind==1?ref_rotate(v,sh,0,mb):ref_rotate(v,sh,mb,kind==0?63u:63u-sh);
        if(kind==3) { // explicitly include every unselected bit from original RA
            for(unsigned bit=0;bit<64;++bit) {
                const unsigned end=63-sh;
                const bool selected=mb<=end ? (bit>=mb && bit<=end) : (bit>=mb || bit<=end);
                if(!selected) result|=before.gpr[target]&(U{1}<<(63-bit));
            }
        }
        want.gpr[target]=result; want.pc=4;
        if(rc) { unsigned field=(result>>63)?8u:(result?4u:2u); field|=before.xer>>31;
                 want.cr=(field<<28)|(before.cr&0x0fffffffu); }
        Ppu stepped=before; auto s=stepped.step(mem);
        check(s.reason==Stop::running && s.retired==1 && s.pc==0 && s.opcode==word && same(stepped,want),
              "MD single-step differs from bit-walk oracle");
        Ppu ran=before; if(kind!=2) { auto z=ran.run(mem,0); check(z.reason==Stop::budget && !z.retired && same(ran,before),"rldicl zero budget"); }
        auto r=ran.run(mem,1);
        check(r.reason==Stop::budget && r.retired==1 && r.pc==4 && !r.opcode && same(ran,want),"MD budget");
        ++n;
    }
    return n;
}
std::size_t word_rotate_tests() {
    // Independent bit walk: Power numbers bits MSD first. Result positions
    // are circular over all 64 bits, while the source cycles modulo 32.
    constexpr U samples[]={0,0xffffffffffffffffull,0xdeadbeef80000001ull,0x876543214f7ea209ull};
    Memory mem(8);std::size_t count=0;
    for(unsigned sh=0;sh<32;++sh) for(unsigned mb=0;mb<32;++mb) for(unsigned me=0;me<32;++me)
    for(U v:samples) {
        U result=0;
        for(unsigned dest=mb+32;;dest=(dest+1)%64) {
            const unsigned k=63-dest,source=(k+32-sh)%32;
            result|=((v>>source)&1u)<<k;
            if(dest==me+32) break;
        }
        for(unsigned rc:{0u,1u}) for(unsigned target:{3u,5u}) {
            const W word=(21u<<26)|(3u<<21)|(target<<16)|(sh<<11)|(mb<<6)|(me<<1)|rc;
            mem.write(0,4,word); auto before=initial(); before.gpr[3]=v;
            if((mb+me+sh)&1) before.xer&=0x7fffffffu;
            auto want=before;want.gpr[target]=result;want.pc=4;
            if(rc) {const auto cr0=(result>>63?8u:result?4u:2u)|(before.xer>>31);
                    want.cr=(want.cr&0x0fffffffu)|(cr0<<28);}
            auto p=before; auto z=p.run(mem,0);check(!z.retired && same(p,before),"rlwinm zero budget");
            auto r=p.run(mem,1);check(r.reason==Stop::budget && r.pc==4 && r.retired==1 && same(p,want),"rlwinm run");
            p=before;r=p.step(mem);check(r.reason==Stop::running && r.retired==1 && r.opcode==word && same(p,want),
                                         "rlwinm step");++count;
        }
    }
    for(unsigned op:{22u}) { // reserved primary opcode between implemented word rotate forms
        const W word=(op<<26)|(3u<<21)|(5u<<16)|0x2a5u;mem.write(0,4,word);
        auto p=initial();const auto before=p;const auto r=p.run(mem,1);
        check(r.reason==Stop::unsupported && !r.retired && same(p,before),"unrelated word op accepted");
    }
    return count;
}
void unrelated_rotate_forms() {
    Memory m(4);
    for(unsigned kind:{5u,6u,7u}) for(unsigned rc:{0u,1u}) {
        auto p=initial();auto before=p;
        const W word=(30u<<26)|(8u<<21)|(4u<<16)|(kind<<2)|rc;
        m.write(0,4,word);auto r=p.run(m,1);
        check(r.reason==Stop::unsupported && !r.retired && r.opcode==word && same(p,before),
              "unimplemented rotate form accepted/modified state");
    }
}
using Bytes=std::array<std::uint8_t,96>;
Bytes bytes(const Memory& m) { Bytes a{}; for (unsigned i=0;i<a.size();++i) a[i]=static_cast<std::uint8_t>(m.read(i,1)); return a; }
W ix(unsigned xo,unsigned reg,unsigned ra,unsigned rb,bool rc=false){return (31u<<26)|(reg<<21)|(ra<<16)|(rb<<11)|(xo<<1)|W(rc);}
std::size_t indexed_tests(unsigned width) {
    Memory mem(96); std::size_t n=0;
    struct Address {unsigned ra,rb; U a,b;};
    const Address rows[]={{4,5,32,8},{4,5,40,1},{4,5,88-width,8},{4,5,89-width,8},{4,5,~U{0}-7,48},
                          {0,5,~U{0},48},{4,0,38,10},{4,4,24,24},{0,0,0,50},{4,5,~U{0},0}};
    for (auto e:rows) for (bool store:{false,true}) if(!store || width==8) for (bool rc:{false,true}) for(unsigned reg:{0u,3u,e.ra,e.rb}) {
        for (unsigned i=0;i<96;++i) mem.write(i,1,(i*71u+5u)&255u);
        const W word=ix(store?149u:(width==4?23u:21u),reg,e.ra,e.rb,rc); mem.write(0,4,word);
        Ppu before=initial(); before.gpr[e.ra]=e.a; before.gpr[e.rb]=e.b;
        auto state=before; auto content=bytes(mem);
        const auto ea=(e.ra?before.gpr[e.ra]:0)+before.gpr[e.rb];
        Stop reason=Stop::budget;
        if(rc) reason=Stop::unsupported;
        else if(ea>content.size()-width) reason=Stop::memory;
        else {
            U value=0; const auto pos=static_cast<unsigned>(ea);
            for(unsigned i=0;i!=width;++i) {
                if(store) content[pos+i]=static_cast<std::uint8_t>(before.gpr[reg]>>(8*(7-i)));
                else value=(value<<8)|content[pos+i];
            }
            if(!store) state.gpr[reg]=value;
            state.pc=4;
        }
        Ppu ran=before; auto zero=ran.run(mem,0);
        check(zero.reason==Stop::budget && zero.retired==0 && same(ran,before),"index zero budget");
        auto r=ran.run(mem,1); bool success=reason==Stop::budget;
        check(r.reason==reason && r.pc==state.pc && r.retired==(success?1u:0u) && r.opcode==(success?0:word)
              && same(state,ran) && bytes(mem)==content,"indexed memory/state/stop differs from byte oracle");
        if(width==4) {
            auto stepped=before;auto st=stepped.step(mem);
            check(st.reason==(success?Stop::running:reason) && st.pc==0 && st.opcode==word &&
                  st.retired==(success?1u:0u) && same(stepped,state) && bytes(mem)==content,"lwzx step");
        }
        ++n;
    }
    return n;
}
void stack_edges() {
    Memory mem(96); Ppu p=initial(); p.gpr[1]=80;
    const W stdu=(62u<<26)|(1u<<21)|(1u<<16)|0xffc1u; // stdu r1,-64(r1)
    mem.write(0,4,stdu); auto result=p.step(mem);
    check(result.reason==Stop::running && p.gpr[1]==16 && mem.read(16,8)==80,"stdu back chain");
    // Existing DS update forms: invalid base/target and out-of-range updates
    // must not change memory or advance PC. Addr 89 tests a partial tail write.
    struct Row {unsigned op,rt,ra; U base; Stop why;};
    const Row invalid[]={{62,1,0,80,Stop::unsupported},{58,4,0,80,Stop::unsupported},
                         {58,1,1,80,Stop::unsupported},{62,1,1,89,Stop::memory},{58,4,1,89,Stop::memory}};
    for(auto e:invalid) {
        auto cpu=initial(); cpu.gpr[e.ra]=e.base; auto before=cpu;
        W word=(e.op<<26)|(e.rt<<21)|(e.ra<<16)|1u; mem.write(0,4,word); auto data=bytes(mem);
        auto r=cpu.run(mem,1);
        check(r.reason==e.why && r.opcode==word && !r.retired && !r.pc && same(cpu,before) && bytes(mem)==data,
              "invalid or faulting stack update changed state");
    }
    for(U pc:{2u,96u}) {
        Ppu cpu=initial(); cpu.pc=pc; auto before=cpu; auto data=bytes(mem); auto r=cpu.step(mem);
        check(r.reason==(pc==2?Stop::alignment:Stop::memory) && !r.retired && r.pc==pc && !r.opcode &&
              same(cpu,before) && bytes(mem)==data,"bad fetch changed state");
    }
}
// The standalone compiler milestone predates LV2's page arena. In integrations
// with that public Memory API, exercise the mapped path as well as flat RAM.
template<class M> bool mapped_pages() {
    if constexpr(requires(M& mem) { mem.allocate_pages(65536,65536); mem.free_pages(0); }) {
        M mem(96); auto base=mem.allocate_pages(65536,65536); check(base!=0,"map test page");
        Ppu p=initial(); p.gpr[4]=base; p.gpr[5]=65528; p.gpr[3]=0x1234000076543210ull;
        mem.write(0,4,ix(149,3,4,5)); mem.write(4,4,ix(21,8,4,5));
        auto ok=p.run(mem,2);
        check(ok.reason==Stop::budget && ok.retired==2 && p.gpr[8]==p.gpr[3] &&
              mem.read(p.gpr[4]+65528,8)==p.gpr[3],"indexed access to last mapped doubleword");
        p.pc=0; ++p.gpr[5]; ++p.gpr[3]; auto old=p; auto cross=p.run(mem,1);
        check(cross.reason==Stop::memory && !cross.retired && same(p,old) &&
              mem.read(p.gpr[4]+65528,8)==p.gpr[8],"cross-page write not atomic");
        p.pc=8;p.gpr[5]=65532;mem.write(8,4,ix(23,8,4,5));
        auto word=p.step(mem);check(word.reason==Stop::running && p.gpr[8]==0x76543210u,"lwzx last mapped word");
        p.pc=8;++p.gpr[5];old=p;auto partial=p.step(mem);
        check(partial.reason==Stop::memory && !partial.retired && same(p,old),"lwzx crosses unmapped page");
        p.pc=4;p.gpr[5]=65529;
        check(mem.free_pages(base),"free test page"); p.pc=4; --p.gpr[5]; old=p; auto after=p.run(mem,1);
        check(after.reason==Stop::memory && !after.retired && same(p,old),"freed page remained readable");
        p.pc=8;p.gpr[5]=65532;old=p;auto freed=p.step(mem);
        check(freed.reason==Stop::memory && !freed.retired && same(p,old),"freed word remained readable");
        return true;
    } else return false;
}

}
int main() {
    try {auto a=rotate_tests(2), left=rotate_tests(0), right=rotate_tests(1), inserted=rotate_tests(3), word=word_rotate_tests(), b=indexed_tests(8), lw=indexed_tests(4); unrelated_rotate_forms(); stack_edges();auto pages=mapped_pages<Memory>();std::cout<<a<<" rldic and "<<left<<" rldicl and "<<right<<" rldicr and "<<inserted<<" rldimi and "<<word<<" rlwinm cases, "<<b<<" indexed doubleword and "<<lw<<" lwzx memory cases; stack/fault checks passed"<<(pages?"; mapped page checks passed":"")<<"\n";}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
