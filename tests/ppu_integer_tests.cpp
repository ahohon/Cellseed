#include "cellseed/cpu.hpp"
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {
using namespace cellseed;
using U = std::uint64_t;
constexpr U sign = U{1} << 63;
constexpr auto sc = 0x44000002u;
void check(bool v, const char* message) { if (!v) throw std::runtime_error(message); }
bool same(const Ppu& a, const Ppu& b) {
    return a.gpr==b.gpr && a.pc==b.pc && a.lr==b.lr && a.ctr==b.ctr && a.xer==b.xer && a.cr==b.cr;
}
std::uint32_t xform(unsigned xo,unsigned d,unsigned a,unsigned b,bool rc) {
    return (31u<<26) | (d<<21) | (a<<16) | (b<<11) | (xo<<1) | (rc?1u:0u);
}
struct Product { U lo, hi; };
// Independent 128-bit product from 64 shift/adds, then signed high-half correction.
Product product(U a,U b) {
    Product sum{0,0}, term{a,0};
    const U original=b;
    for (unsigned i=0; i!=64; ++i) {
        if (b & 1u) {
            U low=sum.lo+term.lo;
            sum.hi += term.hi + (low < sum.lo ? 1u : 0u);
            sum.lo=low;
        }
        term.hi=(term.hi<<1) | (term.lo>>63);
        term.lo<<=1; b>>=1;
    }
    if (a&sign) sum.hi-=original;
    if (original&sign) sum.hi-=a;
    return sum;
}
std::size_t differential(bool nor_only=false) {
    const std::array<U,16> vals{0,1,2,63,64,65,127,128,129,0xdeadbeef0000003full,
        sign-1,sign,sign+1,~U{1},~U{0},0x0123456789abcdefull};
    constexpr std::array<std::array<unsigned,3>,6> regs{{{3,4,5},{3,3,5},{5,3,5},
                                                         {0,1,0},{9,0,9},{31,31,31}}};
    Memory mem(12); mem.write(8,4,sc);
    std::size_t count=0;
    for (unsigned xo : {60u,539u,233u,745u,124u}) if ((xo==124)==nor_only) for (bool rc : {false,true})
    for (const auto& reg : regs) for (U v:vals) for (U w:vals)
    for (std::uint32_t flags : {0x00000000u,0x60000055u,0x80000027u,0xe000007fu}) {
        Ppu before; for (unsigned i=0;i<32;++i) before.gpr[i]=0x1234567800000000ull+i;
        before.pc=4; before.lr=0x22; before.ctr=0xcc; before.xer=flags; before.cr=0x3a6cd419u;
        const auto dest=reg[0], left=reg[1], right=reg[2];
        bool mul=xo==233 || xo==745;
        auto word=mul?xform(xo,dest,left,right,rc):xform(xo,left,dest,right,rc);
        before.gpr[left]=v; before.gpr[right]=w; // aliases must read pre-instruction state
        const auto a=before.gpr[left], b=before.gpr[right];
        Ppu want=before; want.pc=8;
        U out;
        if (mul) {
            auto wide=product(a,b); out=wide.lo;
            if (xo==745) {
                bool overflow=wide.hi!=((out&sign)?~U{0}:0);
                want.xer&=0xbfffffffu;
                if (overflow) want.xer|=0xc0000000u;
            }
        } else if (xo==124) {
            out=0;for(unsigned i=0;i<64;++i) if(!((a>>i)&1) && !((b>>i)&1)) out|=U{1}<<i;
        } else if (xo==60) out=(a|b)-b;
        else { out=a; for (U i=0;i<b%128;++i) out/=2; }
        want.gpr[dest]=out;
        if (rc) {
            unsigned nibble=(out&sign)?8u:(out?4u:2u);
            nibble|=(want.xer&0x80000000u)?1u:0u;
            want.cr=(want.cr & 0x0fffffffu) | (nibble<<28);
        }
        mem.write(4,4,word);
        Ppu step=before; auto s=step.step(mem);
        check(s.reason==Stop::running && s.retired==1 && s.pc==4 && s.opcode==word && same(step,want),
              "single-step disagrees with oracle");
        Ppu run=before; auto zero=run.run(mem,0);
        check(zero.reason==Stop::budget && zero.retired==0 && zero.pc==4 && zero.opcode==0 && same(run,before),
              "zero budget mutated state");
        auto one=run.run(mem,1);
        check(one.reason==Stop::budget && one.retired==1 && one.pc==8 && one.opcode==0 && same(run,want),
              "budget one disagrees with oracle");
        Ppu two=before; auto stop=two.run(mem,2); want.pc=12;
        check(stop.reason==Stop::syscall && stop.retired==2 && stop.pc==8 && stop.opcode==sc && same(two,want),
              "syscall after target opcode disagrees with oracle");
        ++count;
    }
    return count;
}
std::size_t compare_registers(bool algebraic) {
    constexpr U patterns[]={0,1,UINT32_MAX,UINT64_C(0x100000000),UINT64_C(0x8000000000000000),
                          UINT64_C(0x8000000012345678),UINT64_C(0x12345678),UINT64_MAX,0x80000000u,0x7fffffffu,INT64_MAX,UINT64_C(0xfeedfaceffffffff)};
    const auto values=std::span<const U>(patterns).first(algebraic?12:8);
    Memory mem(8);std::size_t n=0;
    for(unsigned field=0;field<8;++field) for(unsigned wide:{0u,1u}) for(unsigned so:{0u,1u})
    for(unsigned ra:{0u,5u}) for(unsigned rb:{0u,6u}) for(auto a:values) for(auto b:values) {
        Ppu before;before.lr=123;before.ctr=456;before.cr=0x9e8d7c6b;
        before.xer=(so<<31)|0x60000055;before.gpr[ra]=a;before.gpr[rb]=b;
        const auto w=(31u<<26)|(field<<23)|(wide<<21)|(ra<<16)|(rb<<11)|((algebraic?0u:32u)<<1);
        mem.write(0,4,w); const U mask=wide?UINT64_MAX:UINT32_MAX;
        auto x=before.gpr[ra]&mask,y=before.gpr[rb]&mask;
        // Bias the sign bit, then compare from MSD to LSD without signed host operations.
        if(algebraic) {const auto bias=U{1}<<(wide?63:31);x^=bias;y^=bias;}
        unsigned outcome=2;
        for(int bit=63;bit>=0;--bit) if(((x^y)>>bit)&1) {outcome=((x>>bit)&1)?4u:8u;break;}
        const unsigned shift=4*(7-field);
        Ppu want=before;want.cr=(before.cr&~(15u<<shift))|((outcome|so)<<shift);want.pc=4;
        auto cpu=before;auto z=cpu.run(mem,0);check(!z.retired && same(cpu,before),"cmpl budget=0");
        auto r=cpu.run(mem,1);check(r.reason==Stop::budget && r.pc==4 && r.retired==1 && same(cpu,want),"cmpl run");
        cpu=before;r=cpu.step(mem);check(r.reason==Stop::running && r.retired==1 && r.opcode==w &&
                                      same(cpu,want),"cmpl step");
        ++n;
    }
    for(unsigned w:{0x7fbf4041u,0x7fff4040u,0x7fff4041u,0x7fff4000u,0x7fbf4001u,0x7fff4001u}) {
        mem.write(0,4,w);Ppu cpu;cpu.cr=0x12345678;auto old=cpu;auto r=cpu.run(mem,1);
        check(r.reason==Stop::unsupported && !r.retired && r.opcode==w && same(cpu,old),"reserved compare accepted");
    }
    return n;
}
std::size_t extend_narrow(unsigned bits) {
    const bool word=bits==32;const auto xo=word?986u:bits==8?954u:922u;
    Memory mem(8);
    constexpr std::array<U,4> high={0, UINT64_C(0xffffffffffffff00),
        UINT64_C(0x0123456789ab3c00), UINT64_C(0xfedcba987654c300)};
    // Every 16-bit input with both record and SO choices. Vary high bits and
    // register identity independently of bit 15; zero is a normal register.
    std::size_t count=0;
    for (unsigned axis=0;axis<(word?2u:1u);++axis)
    for (unsigned lo=0;lo<=(bits==8?UINT8_MAX:UINT16_MAX);++lo) for (unsigned rc:{0u,1u}) for (unsigned so:{0u,1u}) {
        const unsigned pat=(lo+2*rc+so)%4;
        const unsigned src=std::array<unsigned,4>{0,4,0,31}[pat];
        const unsigned dst=std::array<unsigned,4>{0,4,31,0}[pat];
        Ppu before; before.pc=4; before.lr=0xbeef; before.ctr=0xcafe;
        before.cr=0x94a67d28; before.xer=(so<<31)|0x60000055;
        for (unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xd0bad00000000000)+i;
        // Word form spans every value in either 16-bit half; vary the other half
        // through sign/zero boundaries. Ignore all source bits above the operand.
        constexpr std::array<unsigned,4> sides={0,0x7fff,0x8000,0xffff};
        const auto side=sides[(lo+rc+so)%4];
        const unsigned input=word ? (axis ? (lo<<16)|side : (side<<16)|lo) : lo;
        const U span=U{1}<<bits;
        before.gpr[src]=(high[(lo+rc+2*so)%4]&~(span-1))|input;
        const auto value=static_cast<std::int64_t>(input)-
                         static_cast<std::int64_t>(input>=span/2 ? span : 0);
        const auto w=xform(xo,src,dst,0,rc!=0);mem.write(4,4,w);
        Ppu want=before;want.gpr[dst]=static_cast<U>(value);want.pc=8;
        if(rc) want.cr=(want.cr&0x0fffffffu)|(((value<0?8u:value>0?4u:2u)|so)<<28);
        Ppu cpu=before;auto r=cpu.run(mem,0);
        check(r.reason==Stop::budget && r.pc==4 && !r.opcode && !r.retired && same(cpu,before),"extend budget zero");
        r=cpu.run(mem,1);
        check(r.reason==Stop::budget && r.pc==8 && !r.opcode && r.retired==1 && same(cpu,want),"extend one");
        cpu=before;r=cpu.step(mem);
        check(r.reason==Stop::running && r.pc==4 && r.opcode==w && r.retired==1 && same(cpu,want),"extend step");
        ++count;
    }
    for(unsigned rb=1;rb<32;++rb) for(bool rc:{false,true}) {
        const auto w=xform(xo,4,0,rb,rc);
        mem.write(4,4,w);Ppu before;before.pc=4;before.cr=0xabc12345;before.xer=0xe000007f;
        before.gpr[0]=0xf000abcd;before.gpr[4]=0x1234ffff;
        for(bool step:{false,true}) {
            auto cpu=before;auto r=step?cpu.step(mem):cpu.run(mem,2);
            check(r.reason==Stop::unsupported && !r.retired && r.pc==4 && r.opcode==w &&
                  same(cpu,before),"extend reserved RB changed state");
        }
    }
    return count;
}
std::size_t move_from_cr() {
    Memory mem(8);std::size_t count=0;
    for(unsigned field=0;field<8;++field) for(unsigned nibble=0;nibble<16;++nibble)
    for(unsigned dst=0;dst<32;++dst) for(unsigned so:{0u,1u}) {
        const auto shift=4*(7-field);
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=(so<<31)|0x60000055;
        before.cr=(0xa6c179b5u&~(15u<<shift))|(nibble<<shift);
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadf00d888880000)+i;
        const auto w=xform(19,dst,0,0,false);mem.write(4,4,w);
        U value=0;for(unsigned n=0;n<8;++n) value=value*16+((before.cr>>(28-4*n))&15u);
        Ppu want=before;want.gpr[dst]=value;want.pc=8;
        Ppu cpu=before;auto r=cpu.run(mem,0);
        check(r.reason==Stop::budget && r.pc==4 && !r.opcode && !r.retired && same(cpu,before),"mfcr zero");
        r=cpu.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && !r.opcode && r.retired==1 && same(cpu,want),"mfcr run");
        cpu=before;r=cpu.step(mem);check(r.reason==Stop::running && r.pc==4 && r.opcode==w && r.retired==1 && same(cpu,want),"mfcr step");
        ++count;
    }
    for(unsigned bits=1;bits<2048;++bits) {
        const auto w=xform(19,12,(bits>>6)&31u,(bits>>1)&31u,(bits&1u)!=0);
        mem.write(4,4,w);Ppu before;before.pc=4;before.cr=0xdeadbeef;before.xer=0xe000007f;
        before.gpr[12]=~U{0};auto cpu=before;auto r=cpu.run(mem,3);
        check(r.reason==Stop::unsupported && r.retired==0 && r.pc==4 && r.opcode==w && same(cpu,before),"mfcr reserved or other form accepted");
    }
    return count;
}
std::size_t negate() {
    Memory mem(8);std::size_t count=0;
    for(U v:{U{0},U{1},U{2},U{0xffffffff},U{0x80000000},sign-1,sign,sign+1,~U{1},~U{0}})
    for(unsigned src:{0u,4u,31u}) for(unsigned dst:{0u,4u,31u}) for(bool oe:{false,true})
    for(bool rc:{false,true}) for(unsigned flags:{0x20000055u,0x60000055u,0xa0000055u,0xe0000055u}) {
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=flags;before.cr=0x94a67d28;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadf00daaa000000)+i;
        before.gpr[src]=v;
        // Independent bitwise two's complement: retain all bits up to and
        // including the lowest one; invert every more significant bit.
        U value=0;bool flip=false;
        for(unsigned i=0;i<64;++i) {const U bit=(v>>i)&1;value|=(bit^U{flip})<<i;if(bit)flip=true;}
        Ppu want=before;want.gpr[dst]=value;want.pc=8;
        if(oe) {want.xer&=0xbfffffffu;if(v==sign) want.xer|=0xc0000000u;}
        if(rc) {const unsigned n=(value&sign)?8u:value?4u:2u;
                want.cr=(want.cr&0x0fffffffu)|((n|(want.xer>>31))<<28);}
        const auto w=xform(oe?616u:104u,dst,src,0,rc);mem.write(4,4,w);
        Ppu cpu=before;auto r=cpu.run(mem,0);
        check(r.reason==Stop::budget && r.pc==4 && !r.opcode && !r.retired && same(cpu,before),"neg zero");
        r=cpu.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && !r.opcode && r.retired==1 && same(cpu,want),"neg one");
        cpu=before;r=cpu.step(mem);check(r.reason==Stop::running && r.pc==4 && r.opcode==w && r.retired==1 && same(cpu,want),"neg step");
        ++count;
    }
    for(unsigned rb=1;rb<32;++rb) for(bool oe:{false,true}) for(bool rc:{false,true}) {
        const auto w=xform(oe?616u:104u,0,31,rb,rc);mem.write(4,4,w);
        Ppu c;c.pc=4;c.gpr[31]=sign;c.xer=0x20000055;auto old=c;auto r=c.run(mem,3);
        check(r.reason==Stop::unsupported && !r.retired && r.pc==4 && r.opcode==w && same(c,old),"reserved neg accepted");
    }
    return count;
}
std::size_t move_to_one_cr_field() {
    Memory mem(8);std::size_t count=0;
    for(unsigned field=0;field<8;++field) for(unsigned old=0;old<16;++old) for(unsigned next=0;next<16;++next)
    for(unsigned src:{0u,4u,12u,31u}) for(unsigned so:{0u,1u}) {
        const auto shift=4*(7-field), mask=15u<<shift;
        Ppu before;before.pc=4;before.cr=(0xa6c179b5u&~mask)|(old<<shift);before.xer=(so<<31)|0x60000055;
        before.lr=0x100;before.ctr=0xa11;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xdeadbeef01123500)+i;
        before.gpr[src]=UINT64_C(0xdeadbeef00000000)|(0xeca3517bu&~mask)|(next<<shift);
        const auto w=(31u<<26)|(src<<21)|(1u<<20)|((0x80u>>field)<<12)|(144u<<1);
        mem.write(4,4,w);Ppu want=before;want.pc=8;
        // Recreate the register field-by-field, not via a shifted one-hot host mask.
        std::uint32_t expected=0;
        for(unsigned i=0;i<8;++i) expected=expected*16+(i==field?next:(before.cr>>(28-4*i))&15u);
        want.cr=expected;
        Ppu c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && !r.retired && same(c,before),"mtocrf zero");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"mtocrf run");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.opcode==w && same(c,want),"mtocrf step");++count;
    }
    for(unsigned fxm=0;fxm<256;++fxm) for(unsigned l:{0u,1u}) for(unsigned res:{0u,1u}) for(unsigned rc:{0u,1u}) {
        if(!res && !rc && (!l || (fxm!=0 && (fxm&(fxm-1))==0))) continue;
        const auto w=(31u<<26)|(12u<<21)|(l<<20)|(fxm<<12)|(res<<11)|(144u<<1)|rc;
        mem.write(4,4,w);Ppu c;c.pc=4;c.cr=0x1234fedc;c.xer=0xc0000000;c.gpr[12]=~U{0};auto old=c;auto r=c.run(mem,2);
        check(r.reason==Stop::unsupported && !r.retired && r.pc==4 && r.opcode==w && same(c,old),"mtocrf reserved, undefined or other form accepted");
    }
    return count;
}
std::size_t move_to_cr_fields() {
    Memory mem(8);std::size_t count=0;
    for(unsigned fxm=0;fxm<256;++fxm) for(unsigned src:{0u,4u,31u}) for(unsigned so:{0u,1u})
    for(unsigned initial:{0x00000000u,0xa6c179b5u,0xffffffffu})
    for(U v:{UINT64_C(0x00000000fedcba98),UINT64_C(0xfedcba9801234567),UINT64_C(0xffffffff00000000)}) {
        Ppu before;before.pc=4;before.cr=initial;before.xer=(so<<31)|0x60000055;before.lr=123;before.ctr=57;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadc0ffeee000000)+i;
        before.gpr[src]=v;
        const auto w=(31u<<26)|(src<<21)|(fxm<<12)|(144u<<1);mem.write(4,4,w);
        Ppu want=before;want.pc=8;want.cr=0;
        // Walk nibbles in IBM CR0..CR7 order. FXM bit 7 selects the highest nibble.
        for(unsigned i=0;i<8;++i) {
            const bool take=((fxm/(128u>>i))%2)!=0;
            const U source=take?v:initial;
            want.cr=want.cr*16+static_cast<unsigned>((source>>(28-4*i))%16);
        }
        auto c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"mtcrf zero");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"mtcrf run");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==w && same(c,want),"mtcrf step");++count;
    }
    return count;
}
std::size_t cache_touch() {
    Memory mem(32);std::size_t count=0;mem.write(16,8,UINT64_C(0xbadc0ffeece10042));
    for(unsigned a:{0u,3u,31u}) for(unsigned b:{0u,3u,31u})
    for(U va:{U{0},U{1},U{16},U{31},U{32},U{0xd0000000},sign,~U{0}})
    for(U vb:{U{0},U{1},U{16},U{31},U{32},U{0xd0000000},sign,~U{0}}) {
        Ppu before;before.pc=4;before.cr=0x5badbeef;before.xer=0xe000007f;
        before.lr=0xaaa;before.ctr=0xbad;before.gpr[a]=va;before.gpr[b]=vb;
        const auto w=xform(278,0,a,b,false);mem.write(4,4,w);
        const auto image=mem.read(0,8),image2=mem.read(8,8),image3=mem.read(16,8),image4=mem.read(24,8);
        Ppu want=before;want.pc=8;auto c=before;auto r=c.run(mem,0);
        check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"dcbt zero");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"dcbt one");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==w && same(c,want),"dcbt step");
        check(mem.read(0,8)==image && mem.read(8,8)==image2 && mem.read(16,8)==image3 && mem.read(24,8)==image4,"dcbt modified guest memory");
        ++count;
    }
    for(unsigned hint=0;hint<32;++hint) for(bool rc:{false,true}) {
        if(!hint && !rc)continue;
        const auto w=xform(278,hint,0,3,rc);mem.write(4,4,w);Ppu c;c.pc=4;c.gpr[3]=~U{0};c.cr=0x1234fedc;
        auto old=c;auto r=c.run(mem,2);
        check(r.reason==Stop::unsupported && !r.retired && r.pc==4 && r.opcode==w && same(c,old),"dcbt unsupported TH or Rc");
    }
    return count;
}
std::size_t count_leading64() {
    Memory mem(8);std::size_t count=0;
    for(unsigned n=0;n<=64;++n) for(U tail:{U{0},~U{0},U{0x8173aac400ff5342},U{0x1147be589abc1320}})
    for(unsigned mode=0;mode<4;++mode) for(bool rc:{false,true}) for(unsigned so:{0u,1u}) {
        const unsigned dst=std::array<unsigned,4>{0,4,0,31}[mode], src=std::array<unsigned,4>{0,4,31,0}[mode];
        const U first=n<64 ? U{1}<<(63-n) : 0;
        const U v=first ? first|(tail&(first-1)) : 0;
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=(so<<31)|0x60000055;before.cr=0x94a67d28;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadf00daaa000000)+i;
        before.gpr[src]=v;
        Ppu want=before;want.gpr[dst]=n;want.pc=8;
        if(rc) want.cr=(want.cr&0x0fffffffu)|(((n?4u:2u)|so)<<28);
        const auto w=xform(58,src,dst,0,rc);mem.write(4,4,w);
        auto c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"cntlzd zero");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"cntlzd run");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==w && same(c,want),"cntlzd step");
        ++count;
    }
    for(unsigned rb=1;rb<32;++rb) for(bool rc:{false,true}) {
        const auto w=xform(58,4,0,rb,rc);mem.write(4,4,w);Ppu c;c.pc=4;c.gpr[0]=~U{0};c.cr=0x1234fedc;
        auto old=c;auto r=c.run(mem,2);
        check(r.reason==Stop::unsupported && !r.retired && r.pc==4 && r.opcode==w && same(c,old),"reserved cntlzd accepted");
    }
    return count;
}
std::size_t subtract_immediate_carry() {
    Memory mem(8);std::size_t count=0;
    for(unsigned imm=0;imm<=UINT16_MAX;++imm) for(unsigned mode=0;mode<4;++mode) {
        const U si=imm<0x8000u?U{imm}:UINT64_C(0xffffffffffff0000)|imm;
        const U a=mode==0?si:mode==1?si+1:mode==2?si-1:(si^sign);
        const unsigned src=(imm&1)?0u:12u,dst=(imm&2)?src:31u;
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=((imm&4u)?0xe000007fu:0x40000055u);before.cr=0x94a67d28;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xfdecc0ffee000000)+i;
        before.gpr[src]=a;
        // Exact 65-bit add (~RA) + sign-extended immediate + 1 in two 32-bit limbs.
        const U lo=(~a&UINT32_MAX)+(si&UINT32_MAX)+1;
        const U hi=(~a>>32)+(si>>32)+(lo>>32);
        Ppu want=before;want.pc=8;want.gpr[dst]=(hi<<32)|(lo&UINT32_MAX);
        want.xer=(before.xer&~(1u<<29))|(static_cast<unsigned>(hi>>32)<<29);
        const auto w=(8u<<26)|(dst<<21)|(src<<16)|imm;mem.write(4,4,w);
        auto c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"subfic zero");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"subfic one");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==w && same(c,want),"subfic step");
        ++count;
    }
    return count;
}
std::size_t shift_arith_word_imm() {
    Memory mem(8);std::size_t count=0;
    for(unsigned sh=0;sh<32;++sh) for(U v:{U{0},U{1},U{0x80000000},U{0x80000001},
        U{0x7fffffff},U{0xffffffff},U{0xdeadbeef00000080},U{0x0000000180000080},U{0xa9872345fffffff0}})
    for(unsigned mode=0;mode<4;++mode) for(bool rc:{false,true}) for(unsigned flags:{0x40000055u,0xe000007fu}) {
        const unsigned dst=std::array<unsigned,4>{0,4,0,31}[mode], src=std::array<unsigned,4>{0,4,31,0}[mode];
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=flags;before.cr=0x94a67d28;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadf00daaa000000)+i;
        before.gpr[src]=v;
        // Exact floor division by 2^sh (C++ signed division itself truncates toward zero).
        const auto low=v&UINT32_MAX;const auto val=static_cast<std::int64_t>(low)-(low>INT32_MAX?INT64_C(0x100000000):0);
        const auto div=INT64_C(1)<<sh;const bool discarded=val%div!=0;const bool carry=val<0 && discarded;
        const auto result=val/div-(carry?1:0);
        Ppu want=before;want.gpr[dst]=static_cast<U>(result);want.pc=8;
        want.xer=(flags&~(1u<<29))|(unsigned(carry)<<29);
        if(rc) want.cr=(want.cr&0x0fffffffu)|(((result<0?8u:result>0?4u:2u)|(flags>>31))<<28);
        const auto w=xform(824,src,dst,sh,rc);mem.write(4,4,w);
        auto c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"srawi zero");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"srawi run");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==w && same(c,want),"srawi step");++count;
    }
    return count;
}
std::size_t divide_word_unsigned() {
    Memory mem(8);std::size_t count=0;
    for(U va:{U{0},U{1},U{7},U{0xffffffff},U{0x80000000},U{0xbada1000abcdef01}})
    for(U vb:{U{0},U{1},U{3},U{0x80000000},U{0xffffffff},U{0xbeef000000000000},U{0xbeef000000000009}})
    for(unsigned rs:{0u,4u,31u}) for(unsigned rb:{0u,5u,31u}) for(unsigned dst:{0u,4u,5u,31u}) {
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=0xe000007f;before.cr=0x94a67d28;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadf00daaa000000)+i;
        before.gpr[rs]=va;before.gpr[rb]=vb;
        const auto w=xform(459,dst,rs,rb,false);mem.write(4,4,w);
        const auto a=static_cast<unsigned>(before.gpr[rs]),b=static_cast<unsigned>(before.gpr[rb]);
        Ppu want=before;
        U result=0;
        if(b) { // bit-at-a-time restoring long division; no host divide in oracle
            U remainder=0;for(int bit=31;bit>=0;--bit){
                remainder=remainder*2+((a>>bit)&1u);if(remainder>=b){remainder-=b;result|=U{1}<<bit;}}
        } // Model now chooses zero for undefined quotient, as observed in ps3autotests.
        want.gpr[dst]=result;want.pc=8;
        auto c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"divwu zero budget");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==want.pc && r.retired==1 && r.opcode==0 && same(c,want),"divwu run");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 &&
                                    r.opcode==w && same(c,want),"divwu step");++count;
    }
    return count;
}
std::size_t divide_double_unsigned() {
    constexpr std::array<U,10> vals{0,1,2,3,UINT32_MAX,UINT64_C(0x100000000),sign-1,sign,sign+1,~U{0}};
    constexpr std::array<std::array<unsigned,3>,6> regs{{{3,4,5},{3,3,5},{5,3,5},{0,1,0},{9,0,9},{31,31,31}}};
    Memory mem(8);std::size_t count=0;
    for(U va:vals) for(U vb:vals) for(unsigned flags:{0x00000055u,0x60000055u,0xa0000037u,0xe000007fu})
    for(unsigned xo:{457u,969u}) for(bool rc:{false,true}) for(const auto& reg:regs) {
        const auto dest=reg[0],left=reg[1],right=reg[2];
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=flags;before.cr=0x94a67d28;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadf00daaa000000)+i;
        before.gpr[left]=va;before.gpr[right]=vb;
        const auto a=before.gpr[left],b=before.gpr[right];U quotient=0,rem=0;
        if(b) for(int bit=63;bit>=0;--bit) {
            const bool carry=(rem&sign)!=0;rem=rem+rem+((a>>bit)&1);
            if(carry || rem>=b) {rem-=b;quotient|=U{1}<<bit;}
        } // On zero, quotient=0 only asserts this simulator's deterministic choice.
        Ppu want=before;want.gpr[dest]=quotient;want.pc=8;
        if(xo==969) {
            want.xer&=~(1u<<30);
            if(!b) want.xer|=0xc0000000u;
        }
        if(rc) {const auto cmp=(quotient&sign)?8u:(quotient?4u:2u);
            want.cr=(want.cr&0x0fffffffu)|((cmp|(want.xer>>31))<<28);}
        const auto w=xform(xo,dest,left,right,rc);mem.write(4,4,w);
        auto c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"divdu zero budget");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"divdu run");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==w && same(c,want),"divdu step");++count;
    }
    return count;
}
std::size_t multiply_word_low() {
    const std::array<U,9> xs{0,1,2,INT32_MAX,0x80000000u,0x80000001u,UINT32_MAX,
        UINT64_C(0xbada1000abcdef01),UINT64_C(0xdeadbeef00000002)};
    Memory mem(8);std::size_t count=0;
    for(U va:xs) for(U vb:xs) for(unsigned left:{0u,4u,31u}) for(unsigned right:{0u,5u,31u})
    for(unsigned dest:{0u,4u,5u,31u}) {
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=0xe000007f;before.cr=0x94a67d28;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadf00daaa000000)+i;
        before.gpr[left]=va;before.gpr[right]=vb;
        const auto w=xform(235,dest,left,right,false);mem.write(4,4,w);
        auto signed_word=[](U x){U low=x%UINT64_C(0x100000000);return low>INT32_MAX?low-UINT64_C(0x100000000):low;};
        Ppu want=before;want.pc=8;want.gpr[dest]=product(signed_word(before.gpr[left]),signed_word(before.gpr[right])).lo;
        auto c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"mullw zero");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"mullw run");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==w && same(c,want),"mullw step");
        ++count;
    }
    for(unsigned xo:{747u}) for(bool rc:{false,true}) {
        const auto w=xform(xo,0,4,5,rc);mem.write(4,4,w);Ppu c;c.pc=4;c.gpr[4]=INT32_MAX;c.gpr[5]=INT32_MAX;
        auto old=c;auto r=c.run(mem,3);check(r.reason==Stop::unsupported && !r.retired && r.opcode==w && same(c,old),"unsupported mullw variant");
    }
    return count;
}
std::size_t shift_word_register() {
    const std::array<U,7> xs{0,1,INT32_MAX,0x80000001u,UINT32_MAX,
        UINT64_C(0xbada1000abcdef01),UINT64_C(0xffffeeee00000000)};
    constexpr std::array<std::array<unsigned,3>,6> regs{{{3,4,5},{3,3,5},{5,3,5},{0,1,0},{9,0,9},{31,31,31}}};
    Memory mem(8);std::size_t count=0;
    for(unsigned xo:{24u,536u}) for(bool rc:{false,true}) for(const auto& reg:regs)
    for(U va:xs) for(unsigned n=0;n<128;++n) for(unsigned flags:{0x60000055u,0xe000007fu}) {
        const auto dest=reg[0],left=reg[1],right=reg[2];
        Ppu before;before.pc=4;before.lr=123;before.ctr=567;before.xer=flags;before.cr=0x94a67d28;
        for(unsigned i=0;i<32;++i) before.gpr[i]=UINT64_C(0xbadf00daaa000000)+i;
        before.gpr[left]=va;before.gpr[right]=UINT64_C(0xfedcbafe00000100)|n;
        const auto w=xform(xo,left,dest,right,rc);mem.write(4,4,w);
        const auto shift=before.gpr[right]%64;U result=before.gpr[left]%UINT64_C(0x100000000);
        for(U i=0;i<shift;++i) result=xo==24?(result*2)%UINT64_C(0x100000000):result/2;
        Ppu want=before;want.pc=8;want.gpr[dest]=result;
        if(rc) want.cr=(want.cr&0x0fffffffu)|(((result?4u:2u)|(flags>>31))<<28);
        auto c=before;auto r=c.run(mem,0);check(r.reason==Stop::budget && r.pc==4 && !r.retired && same(c,before),"word shift zero budget");
        r=c.run(mem,1);check(r.reason==Stop::budget && r.pc==8 && r.retired==1 && same(c,want),"word shift run");
        c=before;r=c.step(mem);check(r.reason==Stop::running && r.retired==1 && r.pc==4 && r.opcode==w && same(c,want),"word shift step");++count;
    }
    // Ordinary X-form SLW/SRW have three freely chosen GPRs; bit errors in XO must not alias into them.
    for(unsigned xo:{25u,537u}) for(bool rc:{false,true}) {
        const auto w=xform(xo,0,4,5,rc);mem.write(4,4,w);Ppu c;c.pc=4;c.gpr[4]=1;c.gpr[5]=31;
        auto old=c;auto r=c.run(mem,3);check(r.reason==Stop::unsupported && !r.retired && r.opcode==w && same(c,old),"unsupported nearby XO");
    }
    return count;
}
// Independent bit-level reference for the 0.23 instruction families.
constexpr U values023[] = {0, 1, 2, 0x7fffffffu, 0x80000000u, UINT32_MAX,
                           0x0123456789abcdefull, 0xfedcba9876543210ull,
                           sign - 1, sign, sign + 1, -U{3}, -U{2}, -U{1}};
constexpr unsigned regs023[][3] = {{0,8,7}, {4,4,5}, {5,4,5}, {31,31,31}};
constexpr unsigned flags023[] = {0, 0x60000055u, 0x80000031u, 0xe000007fu};
Ppu initial023(const unsigned (&r)[3], U a, U b, unsigned flags) {
    Ppu p;
    for (unsigned i=0;i<32;++i) p.gpr[i] = 0x2a4b6c8d01234500ull+i;
    p.pc=4; p.lr=123; p.ctr=456; p.xer=flags; p.cr=0x9a6cd419;
    p.gpr[r[2]]=b; p.gpr[r[1]]=a;
    return p;
}
void check023(Memory& mem, const Ppu& initial, unsigned w, unsigned dst, U out, unsigned xer) {
    auto want=initial;
    want.pc+=4; want.gpr[dst]=out; want.xer=xer;
    if(w&1u) want.cr=(want.cr & 0x0fffffffu)|((((out&sign)?8u:out?4u:2u)|(xer>>31))<<28);
    mem.write(4,4,w);
    auto p=initial;
    auto step=p.step(mem);
    if (!same(p,want) || step.reason!=Stop::running || step.retired!=1 || step.pc!=4 || step.opcode!=w) {
        std::cerr<<std::hex<<" opcode="<<w<<" expected="<<out<<" got="<<p.gpr[dst]<<" xer="<<xer<<" got="<<p.xer<<'\n';
        throw std::runtime_error("023: step state mismatch");
    }
    p=initial;
    auto run=p.run(mem,1);
    check(same(p,want) && run.reason==Stop::budget && run.retired==1 && run.pc==8 && run.opcode==0,"023: run state mismatch");
}
void reject023(Memory& mem, Ppu before, unsigned w) {
    mem.write(4,4,w); auto p=before; auto r=p.step(mem);
    check(same(p,before)&&r.reason==Stop::unsupported&&!r.retired&&r.pc==4&&r.opcode==w,"023: reserved instruction step");
    p=before;r=p.run(mem,1);
    check(same(p,before)&&r.reason==Stop::unsupported&&!r.retired&&r.pc==4&&r.opcode==w,"023: reserved instruction run");
}
// All carry forms, including SO sticky, reserved unary RB, and source/target aliases.
std::size_t add_sub023() {
    Memory mem(8);std::size_t n=0;
    for(unsigned xo:{266u,10u,138u,234u,202u,40u,8u,136u,232u,200u}) {
        const bool sub=xo==40||xo==8||xo==136||xo==232||xo==200;
        const bool unary=xo==234||xo==202||xo==232||xo==200;
        const bool extra=unary||xo==138||xo==136;
        for (auto& reg:regs023) for (U a:values023) for(U b:values023)
        for (unsigned flags:flags023) for (bool oe:{false,true}) for(bool rc:{false,true}) {
            auto p=initial023(reg,a,b,flags);
            auto x=p.gpr[reg[1]],y=p.gpr[reg[2]];
            if(sub)x=~x;
            if(unary)y=xo==234||xo==232?UINT64_MAX:0;
            unsigned carry=extra?(flags>>29)&1u:unsigned(sub),carry_into_sign=0;
            U out=0;
            for(unsigned bit=0;bit<64;++bit) {
                if(bit==63) carry_into_sign=carry;
                const unsigned sum=unsigned((x>>bit)&1u)+unsigned((y>>bit)&1u)+carry;
                if(sum&1u)out|=U{1}<<bit;
                carry=sum/2;
            }
            unsigned xer=flags;
            if(xo!=266&&xo!=40)xer=(xer&~(1u<<29))|(carry<<29);
            if(oe) {xer&=~(1u<<30);if(carry!=carry_into_sign)xer|=0xc0000000u;}
            const unsigned rb=unary?0u:reg[2];
            check023(mem,p,xform(xo+(oe?512u:0u),reg[0],reg[1],rb,rc),reg[0],out,xer);
            ++n;
        }
        if(unary) for(bool oe:{false,true}) for(bool rc:{false,true})
            reject023(mem,initial023(regs023[0],9,10,0xe000007fu),xform(xo+(oe?512u:0u),3,4,5,rc));
    }
    return n;
}
std::size_t logical023() {
    Memory mem(8);std::size_t n=0;
    for(unsigned xo:{26u,284u,412u,476u}) for(auto& reg:regs023)
    for (U va:values023) for(U vb:values023) for(unsigned flags:flags023) for(bool rc:{false,true}) {
        auto p=initial023(reg,va,vb,flags);auto a=p.gpr[reg[1]], b=p.gpr[reg[2]];
        U out=0;
        if(xo==26) {for(int i=31;i>=0&&!(a&(U{1}<<i));--i)++out;}
        else for(unsigned bit=0;bit<64;++bit) {
            bool aa=(a>>bit)&1u,bb=(b>>bit)&1u;
            if(xo==284?aa==bb:xo==412?aa||!bb:!(aa&&bb))out|=U{1}<<bit;
        }
        check023(mem,p,xform(xo,reg[1],reg[0],xo==26?0u:reg[2],rc),reg[0],out,flags);
        ++n;
    }
    for(bool rc:{false,true}) reject023(mem,initial023(regs023[0],1,2,0),xform(26,3,4,1,rc));
    return n;
}
// Use a bit-by-bit rotate plus explicit circular IBM-numbered mask selection.
// This also verifies wrapping into the upper word (not merely modulo-32 masking).
std::size_t rotate023() {
    Memory mem(8);std::size_t n=0;
    for(unsigned op:{20u,23u,30u}) for(auto& reg:regs023)
    for(U a:{U{0},U{1},U{UINT64_MAX},U{0xdeadbeef01234567ull},U{0x0123456789abcdefull}})
    for(unsigned sh=0;sh<(op==30?64u:32u);++sh)
    for(unsigned mb=0;mb<(op==30?64u:32u);++mb)
    for(unsigned me=0;me<(op==30?2u:32u);++me)
    for(bool rc:{false,true}) {
        const auto p=initial023(reg,a,0xabcdef0123456700ull|sh,0xe000007fu);
        const unsigned k=op==20?sh:static_cast<unsigned>(p.gpr[reg[2]]&(op==30?63u:31u));
        U rot=0;
        const unsigned width=op==30?64u:32u;
        for(unsigned bit=0;bit<64;++bit) {
            if((p.gpr[reg[1]]>>((bit+width-k)%width))&1u)rot|=U{1}<<bit;
        }
        const unsigned begin=op==30?(me==0?mb:0u):32u+mb;
        const unsigned end=op==30?(me==0?63u:mb):32u+me;
        U mask=0;
        for(unsigned bit=0;bit<64;++bit) {
            if(begin<=end?(bit>=begin&&bit<=end):(bit>=begin||bit<=end))mask|=U{1}<<(63-bit);
        }
        const U out=(rot&mask)|(op==20?p.gpr[reg[0]]&~mask:0u);
        const unsigned common=(op<<26)|(reg[1]<<21)|(reg[0]<<16)|unsigned(rc);
        const unsigned w=op==30?common|(reg[2]<<11)|((mb&31u)<<6)|(mb&32u)|((8+me)<<1)
                         :common|((op==20?sh:reg[2])<<11)|(mb<<6)|(me<<1);
        check023(mem,p,w,reg[0],out,p.xer);++n;
    }
    for(unsigned xo=10;xo<16;++xo) for(bool rc:{false,true})
        reject023(mem,initial023(regs023[0],1,2,0),(30u<<26)|(8u<<21)|(7u<<11)|(xo<<1)|unsigned(rc));
    return n;
}
// Independent restoring long division and shift/add wide product.
std::size_t mul_div023() {
    Memory mem(8);std::size_t n=0;
    for(unsigned xo:{9u,11u,73u,75u,235u,459u,491u}) for(auto& reg:regs023)
    for(U va:values023) for(U vb:values023) for(unsigned flags:flags023)
    for(bool rc:{false,true}) for(bool oe:{false,true}) {
        if(oe&&xo<459)continue;
        auto p=initial023(reg,va,vb,flags);auto a=p.gpr[reg[1]],b=p.gpr[reg[2]];
        U out=0;unsigned xer=flags;
        if(xo==9||xo==73) {
            // Shift-add unsigned wide product via signed helper, restore correction for unsigned.
            out=product(a,b).hi;
            if(xo==9){if(a&sign)out+=b;if(b&sign)out+=a;}
        } else if(xo<459) {
            a%=U{1}<<32;b%=U{1}<<32;
            if(xo!=11){if(a>INT32_MAX)a-=U{1}<<32;if(b>INT32_MAX)b-=U{1}<<32;}
            const auto v=product(a,b).lo;
            out=xo==235?v:v>>32;
            if(xo==75&&out>INT32_MAX)out-=U{1}<<32;
        } else {
            a%=U{1}<<32;b%=U{1}<<32;
            const bool overflow=!b||(xo==491&&a==0x80000000u&&b==UINT32_MAX);
            if(!overflow) {
                const bool na=xo==491&&a>INT32_MAX, nb=xo==491&&b>INT32_MAX;
                const U ma=na?(U{1}<<32)-a:a,mb=nb?(U{1}<<32)-b:b;
                U rem=0;
                for(int bit=31;bit>=0;--bit) {rem=rem+rem+((ma>>bit)&1u);if(rem>=mb){rem-=mb;out|=U{1}<<bit;}}
                if(na!=nb)out=(-out)&UINT32_MAX;
            }
            if(oe){xer&=~(1u<<30);if(overflow)xer|=0xc0000000u;}
        }
        check023(mem,p,xform(xo+(oe?512u:0u),reg[0],reg[1],reg[2],rc),reg[0],out,xer);++n;
    }
    return n;
}

void stops() {
    Memory mem(8); const auto valid=xform(233,3,4,5,true); mem.write(0,4,valid);
    Ppu cpu; cpu.gpr[4]=6; cpu.gpr[5]=7; cpu.xer=0xe000007f; cpu.cr=0x09abcdef;
    Ppu want=cpu; want.pc=4; want.gpr[3]=42; want.cr=0x59abcdef;
    auto r=cpu.run(mem,10);
    check(r.reason==Stop::unsupported && r.retired==1 && r.pc==4 && r.opcode==0 && same(cpu,want),
          "invalid opcode should not retire");
    cpu.pc=8; want=cpu; auto m=cpu.run(mem,2);
    check(m.reason==Stop::memory && m.retired==0 && m.pc==8 && m.opcode==0 && same(cpu,want),"fetch fault");
    cpu.pc=2; want=cpu; auto n=cpu.run(mem,2);
    check(n.reason==Stop::alignment && n.retired==0 && n.pc==2 && n.opcode==0 && same(cpu,want),"align fault");
}
}
int main() {
    try { auto n=differential(), no=differential(true); auto c=compare_registers(false), a=compare_registers(true); const auto b=extend_narrow(8), e=extend_narrow(16), w=extend_narrow(32); const auto m=move_from_cr(); const auto g=negate(); const auto t=move_to_one_cr_field(), tf=move_to_cr_fields(); const auto h=cache_touch(); const auto z=count_leading64(); const auto su=subtract_immediate_carry(); const auto sa=shift_arith_word_imm(); const auto dv=divide_word_unsigned(), dd=divide_double_unsigned(); const auto mu=multiply_word_low(); const auto ws=shift_word_register(); const auto a23=add_sub023(), l23=logical023(), r23=rotate023(), m23=mul_div023(); stops(); std::cout << n << " PPU integer differential cases; "<<no<<" nor cases; "<<c<<" cmpl and "<<a<<" signed cmp cases; "<<b<<" extsb and "<<e<<" extsh and "<<w<<" extsw and "<<m<<" mfcr and "<<g<<" neg and "<<t<<" mtocrf and "<<tf<<" mtcrf and "<<h<<" dcbt and "<<z<<" cntlzd and "<<su<<" subfic and "<<sa<<" srawi and "<<dv<<" divwu and "<<dd<<" divdu and "<<mu<<" mullw and "<<ws<<" slw/srw; "<<a23<<" add/sub, "<<l23<<" logical, "<<r23<<" rotate, "<<m23<<" multiply/divide (0.23) cases; fault checks passed\n"; }
    catch(const std::exception& e){ std::cerr << e.what() << '\n';return 1; }
}
