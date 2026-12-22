#include "cellseed/cpu.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cfenv>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

namespace {
using namespace cellseed;
using U=std::uint64_t;
constexpr unsigned FX=0x80000000u,VX=0x20000000u,OX=0x10000000u,UX=0x08000000u,ZX=0x04000000u,XX=0x02000000u;
constexpr unsigned SNAN_FLAG=0x01000000u,ISI=0x00800000u,IDI=0x00400000u,ZDZ=0x00200000u,IMZ=0x00100000u,CVI=0x100u;
struct Format {unsigned fraction,exp_bits;int bias;constexpr U top() const{return U{1}<<fraction;}constexpr U sign() const{return U{1}<<(fraction+exp_bits);}constexpr U inf() const{return sign()-top();}};
constexpr Format fp32{23,8,127},fp64{52,11,1023};
constexpr U words32[]={0,0x80000000u,1,0x80000001u,0x7fffffu,0x807fffffu,0x800000u,0x80800000u,0x800001u,
    0x3f800000u,0xbf800000u,0x3f000000u,0xbf000000u,0x33800000u,0x33000000u,0x3f800001u,0x3fc00000u,
    0x7f7fffffu,0xff7fffffu,0x7f800000u,0xff800000u,0x7fc00000u,0xffc01234u,0x7f800001u,0xff800001u};
constexpr U words64[]={0,0x8000000000000000ull,1,0x8000000000000001ull,0x000fffffffffffffull,0x800fffffffffffffull,
    0x0010000000000000ull,0x8010000000000000ull,0x0010000000000001ull,
    0x3ff0000000000000ull,0xbff0000000000000ull,0x3fe0000000000000ull,0xbfe0000000000000ull,
    0x3ca0000000000000ull,0x3c90000000000000ull,0x3ff0000000000001ull,0x3ff8000000000000ull,
    0x7fefffffffffffffull,0xffefffffffffffffull,0x7ff0000000000000ull,0xfff0000000000000ull,0x7ff8000000000000ull,
    0xfff812345678abcdull,0x7ff0000000000001ull,0xfff0000000000001ull,
    0x3ff0000010000000ull,0x3ff0000010000001ull,0x3ff0000030000000ull,
    0x3690000000000000ull,0x3690000000000001ull,0x36a0000000000000ull,0x380fffffe0000000ull,0x380fffffe0000001ull,
    0x47efffffe0000000ull,0x47effffff0000000ull,0x41dfffffffc00000ull,0x41e0000000000000ull,
    0xc1e0000000000000ull,0x43e0000000000000ull,0xc3e0000000000000ull,0x43dfffffffffffffull};
std::size_t cases=0;
constexpr unsigned enc(unsigned op,unsigned rt,unsigned ra,unsigned rb,unsigned xo,bool rc=false){return op<<26|rt<<21|ra<<16|rb<<11|xo<<1|unsigned(rc);}
U promote(unsigned w){
    if((w&0x7fffffffu)>0x7f800000u)return U{w>>31}<<63|0x7ff0000000000000ull|U{w&0x7fffffu}<<29;
    return std::bit_cast<U>(static_cast<double>(std::bit_cast<float>(w)));
}
bool same(const Ppu& a,const Ppu& b){return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.fpscr==b.fpscr&&a.cr==b.cr&&a.xer==b.xer&&a.lr==b.lr&&a.ctr==b.ctr&&a.pc==b.pc;}
Ppu initial(unsigned flags){
    Ppu p;p.lr=123;p.ctr=456;p.xer=0xe000007fu;p.cr=0x12345678;p.fpscr=flags;p.vscr=0x10001u;
    for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234000000000000ull+i;p.fpr[i]=0xabcdaaaaa0000000ull+i;
        for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<std::uint8_t>(i*31+j*19);}
    return p;
}
void run(Ppu p,Ppu expected,unsigned op,Stop reason=Stop::running){
    Memory mem(8);mem.write(0,4,op);mem.write(4,4,0xabcd1234u);
    if(reason==Stop::running)expected.pc=4;
    for(bool single:{false,true}){
        auto c=p;auto m=mem;const auto r=single?c.step(m):c.run(m,1);
        const auto stop=(!single&&reason==Stop::running)?Stop::budget:reason;
        if(r.reason!=stop||r.retired!=unsigned(reason==Stop::running)||r.pc!=(stop==Stop::budget?4u:0u)||r.opcode!=(stop==Stop::budget?0u:op)||!same(c,expected)){
            const unsigned rt=(op>>21)&31u;
            std::cerr<<std::hex<<"word "<<op<<" fpscr actual "<<c.fpscr<<" expected "<<expected.fpscr<<" result "<<c.fpr[rt]<<" expected "<<expected.fpr[rt]<<" a="<<p.fpr[3]<<" b="<<p.fpr[5]<<'\n';
            throw std::runtime_error("full FPU state mismatch");
        }
        if(m.read(0,4)!=mem.read(0,4)||m.read(4,4)!=mem.read(4,4))throw std::runtime_error("FP arithmetic changed memory");
    }
    ++cases;
}
// Oracle uses exact 4608-bit integers on a common binary grid 2^-2200.
// Independent of the runtime's compact GRS and division restoring loop.
struct Big {
    std::array<U,72> limbs{};
    void add(Big b){U carry=0;for(unsigned i=0;i<limbs.size();++i){const auto s=limbs[i]+b.limbs[i],t=s+carry;carry=U(s<limbs[i]||t<s);limbs[i]=t;}if(carry)throw std::runtime_error("oracle overflow");}
    int cmp(const Big& b)const{for(unsigned i=static_cast<unsigned>(limbs.size());i>0;--i){if(limbs[i-1]<b.limbs[i-1])return -1;if(limbs[i-1]>b.limbs[i-1])return 1;}return 0;}
    void sub(const Big& b){U borrow=0;for(unsigned i=0;i<limbs.size();++i){const auto s=limbs[i]-b.limbs[i],t=s-borrow;borrow=U(limbs[i]<b.limbs[i]||s<borrow);limbs[i]=t;}if(borrow)throw std::runtime_error("oracle underflow");}
};
struct Magnitude{U sig;int scale;};
Magnitude decode(U value,Format f){const U mag=value&~f.sign(),exp=mag>>f.fraction,frac=mag&(f.top()-1);return {frac|(exp?f.top():0),static_cast<int>(exp?exp:1)-f.bias-static_cast<int>(f.fraction)};}
Big exact(Magnitude a){
    Big b;const int index=a.scale+2200;if(index<0||index>=4500)throw std::runtime_error("oracle shift");
    for(unsigned i=0;i<64;++i)if((a.sig>>i)&1u){const unsigned k=static_cast<unsigned>(index)+i;b.limbs[k/64]|=U{1}<<(k%64);}
    return b;
}
Big product(Magnitude a,Magnitude b){
    Big result;
    for(unsigned i=0;i<64;++i)if((b.sig>>i)&1u)result.add(exact({a.sig,a.scale+b.scale+static_cast<int>(i)}));
    return result;
}
unsigned cls(U value,Format f){const auto m=value&~f.sign();const bool neg=(value&f.sign())!=0;if(m>f.inf())return 17;if(m==f.inf())return neg?9:5;if(!m)return neg?18:2;if(m<f.top())return neg?24:20;return neg?8:4;}
struct R{U bits;unsigned exc;bool fr,fi;};
R rounded_result(U result,Big reference,Format f){
    if((result&~f.sign())==f.inf())return {result,OX|XX,true,true};
    const auto delivered=exact(decode(result,f));const int cmp=delivered.cmp(reference);
    const bool tiny=reference.cmp(exact({1,1-f.bias}))<0;
    return {result,cmp?(XX|(tiny?UX:0u)):0u,cmp>0,cmp!=0};
}
// Host numerical value is an independent IEEE RN oracle; exact Big comparison
// derives exceptions, guard-related FR and FI without relying on host FPSCR.
R binary(U a,U b,Format f,unsigned kind){
    const U ma=a&~f.sign(),mb=b&~f.sign(),quiet=f.top()/2;
    if(ma>f.inf()||mb>f.inf())return {(ma>f.inf()?a:b)|quiet,
        ((ma>f.inf()&&!(a&quiet))||(mb>f.inf()&&!(b&quiet)))?SNAN_FLAG:0u,false,false};
    const bool neg_a=(a&f.sign())!=0,neg_b=((b&f.sign())!=0)^(kind==20);
    const U sign=(neg_a!=neg_b)?f.sign():0;
    if(kind==25||kind==18){
        if(kind==25&&((ma==f.inf()&&!mb)||(mb==f.inf()&&!ma)))return {f.inf()|quiet,IMZ,false,false};
        if(kind==18&&ma==f.inf()&&mb==f.inf())return {f.inf()|quiet,IDI,false,false};
        if(kind==18&&!ma&&!mb)return {f.inf()|quiet,ZDZ,false,false};
        if(ma==f.inf())return {sign|f.inf(),0,false,false};
        if(kind==18&&!mb)return {sign|f.inf(),ZX,false,false};
        if(mb==f.inf())return {kind==18?sign:sign|f.inf(),0,false,false};
        if(!ma||!mb)return {sign,0,false,false};
    }else if(ma==f.inf()||mb==f.inf()){
        if(ma==mb&&neg_a!=neg_b)return {f.inf()|quiet,ISI,false,false};
        return {ma==f.inf()?a:mb|(neg_b?f.sign():0),0,false,false};
    }
    U result;
    if(f.fraction==23){const volatile float x=std::bit_cast<float>(static_cast<unsigned>(a)),y=std::bit_cast<float>(static_cast<unsigned>(b));
        const float z=kind==21?x+y:kind==20?x-y:kind==25?x*y:x/y;result=std::bit_cast<unsigned>(z);
    }else{const volatile double x=std::bit_cast<double>(a),y=std::bit_cast<double>(b);
        const double z=kind==21?x+y:kind==20?x-y:kind==25?x*y:x/y;result=std::bit_cast<U>(z);}
    if(kind==18){
        if((result&~f.sign())==f.inf())return {result,OX|XX,true,true};
        const auto da=decode(a,f),db=decode(b,f),dz=decode(result,f);
        const int cmp=product(dz,db).cmp(exact(da));
        const bool tiny=exact(da).cmp(product(db,{1,1-f.bias}))<0;
        return {result,cmp?(XX|(tiny?UX:0u)):0u,cmp>0,cmp!=0};
    }
    Big reference;
    if(kind==25)reference=product(decode(a,f),decode(b,f));
    else{reference=exact(decode(a,f));auto rhs=exact(decode(b,f));if(neg_a==neg_b)reference.add(rhs);
        else if(reference.cmp(rhs)<0){rhs.sub(reference);reference=rhs;}else reference.sub(rhs);}
    return rounded_result(result,reference,f);
}
void set_result(Ppu& want,R r,unsigned rt,unsigned classification,bool rc,bool single){
    if(r.exc&~want.fpscr)want.fpscr|=FX;
    want.fpscr|=r.exc;
    if(r.exc&(SNAN_FLAG|ISI|IDI|ZDZ|IMZ|CVI))want.fpscr|=VX;
    want.fpscr=(want.fpscr&~0x0007f000u)|(unsigned(r.fr)<<18)|(unsigned(r.fi)<<17)|(classification<<12);
    if(rc)want.cr=(want.cr&0xf0ffffffu)|((want.fpscr>>4)&0x0f000000u);
    want.fpr[rt]=single?promote(static_cast<unsigned>(r.bits)):r.bits;
}
void binary_case(U a,U b,Format f,unsigned kind,unsigned rt,bool rc,unsigned flags){
    auto p=initial(flags);const bool single=f.fraction==23;
    p.fpr[3]=single?promote(static_cast<unsigned>(a)):a;p.fpr[5]=single?promote(static_cast<unsigned>(b)):b;
    auto want=p;const auto r=binary(a,b,f,kind);set_result(want,r,rt,cls(r.bits,f),rc,single);
    const unsigned op=kind==25?enc(single?59u:63u,rt,3,0,(5u<<5)|kind,rc):enc(single?59u:63u,rt,3,5,kind,rc);
    run(p,want,op);
}
void arithmetic(){
    std::mt19937 rng(272718);
    for(unsigned kind:{18u,20u,21u,25u}){
        // FMULS already validated in 0.24; its older undefined overflow FR choice remains unchanged.
        if(kind!=25)for(U a:words32)for(U b:words32)for(bool rc:{false,true})binary_case(a,b,fp32,kind,rc?3:5,rc,0);
        for(U a:words64)for(U b:words64)for(bool rc:{false,true})binary_case(a,b,fp64,kind,rc?3:5,rc,0);
        for(unsigned i=0;i<4000;++i){
            const unsigned flags=i&1u?FX|VX|SNAN_FLAG|XX:0;
            U a=(U{rng()}<<32)|rng(),b=(U{rng()}<<32)|rng();
            binary_case(a,b,fp64,kind,i%3?0u:3u,(i&2u)!=0,flags);
            if(kind!=25)binary_case(a&UINT32_MAX,b&UINT32_MAX,fp32,kind,i%3?0u:5u,(i&2u)!=0,flags);
        }
    }
}
R frsp(U a){
    if((a&~fp64.sign())>fp64.inf()){
        const U out=(a>>32&0x80000000u)|fp32.inf()|((a&(fp64.top()-1u))>>29)|fp32.top()/2;
        return {out,(a&(fp64.top()/2))?0u:SNAN_FLAG,false,false};
    }
    if((a&~fp64.sign())==fp64.inf())return {(a>>32&0x80000000u)|fp32.inf(),0,false,false};
    const volatile double d=std::bit_cast<double>(a);const float out=static_cast<float>(d);
    return rounded_result(std::bit_cast<unsigned>(out),exact(decode(a,fp64)),fp32);
}
R fcfid(U a){const volatile auto in=std::bit_cast<std::int64_t>(a);const double out=static_cast<double>(in);
    return rounded_result(std::bit_cast<U>(out),exact({a>>63?-a:a,0}),fp64);}
R fcti(U a,bool word,bool zero){
    const bool neg=(a>>63)!=0;const U mag=a&~fp64.sign(),sign=word?U{1}<<31:U{1}<<63;
    const auto finish=[word](U result,unsigned exc,bool fr,bool fi){if(word&&(result&0x80000000u))result|=0xffffffff00000000ull;return R{result,exc,fr,fi};};
    if(mag>=fp64.inf())return finish(mag>fp64.inf()||neg?sign:sign-1u,CVI|((mag>fp64.inf()&&!(a&(fp64.top()/2)))?SNAN_FLAG:0u),false,false);
    const double d=std::bit_cast<double>(a),rounded=zero?std::trunc(d):std::nearbyint(d);
    const double bound=std::ldexp(1.0,word?31:63);
    if(rounded>=bound||rounded<-bound)return finish(neg?sign:sign-1u,CVI,false,false);
    const bool inexact=rounded!=d,fr=std::abs(rounded)>std::abs(d);
    return finish(static_cast<U>(static_cast<std::int64_t>(rounded)),inexact?XX:0u,fr,inexact);
}
void conversion(){
    const auto check=[](unsigned xo,U a,bool rc,unsigned dest,unsigned flags){
        auto p=initial(flags);p.fpr[5]=a;auto want=p;const bool to_int=xo==14||xo==15||xo==814||xo==815,single=xo==12;
        const auto r=single?frsp(a):xo==846?fcfid(a):fcti(a,xo==14||xo==15,xo==15||xo==815);
        set_result(want,r,dest,to_int?0u:cls(r.bits,single?fp32:fp64),rc,single);
        run(p,want,enc(63,dest,0,5,xo,rc));
    };
    constexpr U ints[]={0,1,UINT64_MAX,0x0020000000000000ull,0x0020000000000001ull,0x0020000000000003ull,
        0x7fffffffffffffffull,0x8000000000000000ull,0x8000000000000001ull,0x8000000000000400ull,0x8000000000000401ull};
    std::mt19937 rng(183);
    for(unsigned xo:{12u,846u,14u,15u,814u,815u}){
        for(U a:words64)for(bool rc:{false,true})for(unsigned dest:{0u,5u})check(xo,a,rc,dest,0);
        if(xo==846)for(U a:ints)for(bool rc:{false,true})check(xo,a,rc,5,0);
        for(unsigned i=0;i<4000;++i){U a=(U{rng()}<<32)|rng();check(xo,a,(i&1u)!=0,i%2?0u:5u,i&2u?FX|VX|SNAN_FLAG|XX:0u);}
    }
}
void rejected(){
    auto p=initial(0);p.fpr[3]=promote(0x3f800000u);p.fpr[5]=promote(0x40000000u);
    for(unsigned op:{enc(59,0,3,5,21+(1u<<5)),enc(63,0,3,5,21+(1u<<5)),enc(63,0,3,5,12),enc(63,0,3,5,846),enc(63,0,3,5,14),enc(63,0,3,5,25)})
        run(p,p,op,Stop::unsupported);
    for(unsigned control:{1u,2u,3u,4u,0x10u,0x80u}){
        p.fpscr=control;
        for(unsigned op:{enc(59,0,3,5,18),enc(63,0,3,5,21),enc(63,0,3,5,18),enc(63,0,3,0,(5u<<5)|25u),enc(63,0,0,5,12),enc(63,0,0,5,846),enc(63,0,0,5,814)})
            run(p,p,op,Stop::model_limit);
    }
    p.fpscr=0;p.fpr[3]=0x3ff0000000000001ull;
    for(unsigned kind:{18u,20u,21u})run(p,p,enc(59,0,3,5,kind),Stop::model_limit);
}
}
int main(){try{
    static_assert(sizeof(float)==4&&sizeof(double)==8&&std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559);
    if(std::fesetround(FE_TONEAREST)!=0)throw std::runtime_error("host RN not available");
    arithmetic();conversion();rejected();
    std::cout<<"PPU FPU 0.27: "<<cases<<" cases passed (add/sub/mul/div, FRSP, FCFID, FCTI)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
