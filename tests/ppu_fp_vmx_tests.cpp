#include "cellseed/cpu.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

namespace {
using namespace cellseed;
using U=std::uint64_t;
using V=Ppu::Vector;
constexpr unsigned fx=0x80000000u,vx=0x20000000u,ox=0x10000000u,ux=0x08000000u,xx=0x02000000u;
constexpr unsigned snan=0x01000000u,imz=0x00100000u,vc=0x00080000u;
constexpr unsigned sign32=0x80000000u;
constexpr U sign64=U{1}<<63;
std::size_t cases=0;
void check(bool v,const char* msg){if(!v)throw std::runtime_error(msg);}
bool same(const Ppu& a,const Ppu& b){
    return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.fpscr==b.fpscr&&
           a.cr==b.cr&&a.xer==b.xer&&a.lr==b.lr&&a.ctr==b.ctr&&a.pc==b.pc;
}
Ppu initial(){
    Ppu p;
    p.pc=0;p.lr=0x1234;p.ctr=0x5678;p.cr=0x12345678;p.xer=0xe000007fu;
    p.fpscr=0x80014000u;p.vscr=0x10001u;
    for(unsigned i=0;i<32;++i){p.gpr[i]=0x1234000000000000ull+i;p.fpr[i]=0xf000012300000000ull+i;
        for(unsigned j=0;j<16;++j)p.vr[i][j]=static_cast<std::uint8_t>(i*31+j*19);}
    return p;
}
constexpr unsigned dform(unsigned op,unsigned rt,unsigned ra,unsigned imm){return op<<26|rt<<21|ra<<16|(imm&65535u);}
constexpr unsigned xform(unsigned op,unsigned rt,unsigned ra,unsigned rb,unsigned xo,bool rc=false){return dform(op,rt,ra,rb<<11|xo<<1|unsigned(rc));}
constexpr unsigned vxform(unsigned rt,unsigned ra,unsigned rb,unsigned xo){return dform(4,rt,ra,rb<<11|xo);}
void run_case(Ppu before,Ppu want,Memory mem,Memory expected,unsigned op,Stop reason=Stop::running){
    mem.write(0,4,op);expected.write(0,4,op);
    if(reason==Stop::running)want.pc=4;
    for(bool single:{false,true}){
        auto p=before;auto m=mem;const auto r=single?p.step(m):p.run(m,1);
        const auto stop=reason==Stop::running&&!single?Stop::budget:reason;
        const bool ok=r.reason==stop&&r.retired==unsigned(reason==Stop::running)&&r.pc==(stop==Stop::budget?4u:0u)
            &&r.opcode==(stop==Stop::budget?0u:op)&&same(p,want);
        if(!ok){std::cerr<<std::hex<<"word="<<op<<" fpscr got="<<p.fpscr<<" want="<<want.fpscr<<" fpr0 got="<<p.fpr[0]<<" want="<<want.fpr[0]<<" reason="<<unsigned(r.reason)<<" want="<<unsigned(stop)<<'\n';throw std::runtime_error("full state mismatch");}
        for(unsigned i=0;i<m.size();++i)check(m.read(i,1)==expected.read(i,1),"memory mismatch");
    }
    ++cases;
}
// Finite conversion is independent host IEEE widening; NaNs are handled as raw payloads
// to avoid the host quieting signaling NaNs (which PPC load must not do).
U promote(unsigned w){
    if((w&0x7fffffffu)>0x7f800000u) {
        return U{w>>31}<<63|0x7ff0000000000000ull|U{w&0x7fffffu}<<29;
    }
    return std::bit_cast<U>(static_cast<double>(std::bit_cast<float>(w)));
}
constexpr unsigned patterns[]={0,sign32,1,0x80000001u,0x7fffffu,0x807fffffu,0x800000u,0x80800000u,
    0x00800001u,0x3f800000u,0xbf800000u,0x3f000000u,0x3f800001u,0x3fc00000u,0x3fa00000u,
    0x7f7fffffu,0xff7fffffu,0x7f800000u,0xff800000u,0x7fc00000u,0xffc01234u,0x7f800001u,0xff800001u};
void fp_load_store(){
    std::mt19937 rng(62402);
    // All encoding forms across r0 zero-base, RA corresponding to FRT (different register files),
    // RA=RB aliased addressing, positive/negative displacements, and word-aligned doublewords.
    constexpr unsigned xos[]={535,567,599,631,663,695,727,759,983};
    for(unsigned kind=0;kind<17;++kind)for(unsigned mode=0;mode<5;++mode)for(unsigned w:patterns){
        const bool indexed=kind>=8;const unsigned x=indexed?xos[kind-8]:0;
        const bool update=indexed?(x==567||x==631||x==695||x==759):bool(kind&1u);
        const bool load=indexed?x<663:kind<4;
        const bool single=indexed?(x==535||x==567||x==663||x==695):kind==0||kind==1||kind==4||kind==5;
        const bool integer=x==983;const unsigned bytes=single||integer?4:8;
        auto p=initial();Memory mem(160);
        const unsigned rt=mode==0?0:mode==1?4:31,ra=mode==0?0:4,rb=mode==2?4:5;
        const unsigned disp=mode==3?0xfffcu:4u;
        p.gpr[ra]=32;p.gpr[rb]=mode==2?32:mode==4?0xfffffffffffffffcull:64u;
        const U base=ra?p.gpr[ra]:0;
        const U target=indexed?base+p.gpr[rb]:base+(mode==3?U(-4):U(4));
        // If target is an instruction location, place data elsewhere for valid test case.
        if(target<8||target+bytes>160)continue;
        const U bits=promote(w);p.fpr[rt]=bits;
        if(load)mem.write(target,bytes,single?w:bits);
        auto want=p;auto after=mem;
        const auto op=indexed?xform(31,rt,ra,rb,x):dform(48+kind,rt,ra,disp);
        if(update&&ra==0){run_case(p,p,mem,mem,op,Stop::unsupported);continue;}
        if(update)want.gpr[ra]=target;
        if(load)want.fpr[rt]=bits;
        else after.write(target,bytes,single?w:bits);
        run_case(p,want,mem,after,op);
    }
    // Large deterministic raw bit sample across subnormals, infinities, and both NaN payload classes.
    for(unsigned i=0;i<25000;++i){
        const unsigned w=i<10000?(i&1?sign32:0)|(i*769u&0x7fffffu):static_cast<unsigned>(rng());
        auto p=initial();Memory mem(24);p.gpr[3]=16;mem.write(16,4,w);
        auto want=p;want.fpr[0]=promote(w);
        run_case(p,want,mem,mem,dform(48,0,3,0));
        auto back=want;auto expected=mem;expected.write(20,4,w);
        run_case(want,back,mem,expected,dform(52,0,3,4));
    }
    // STFS truncates a finite double according to ISA field mapping; it is not IEEE rounding.
    for(const auto& row:std::array<std::array<U,2>,6>{{
        {0x3f80123456789abcull,0x3c0091a2u},{0x3ff000001fffffffull,0x3f800000u},
        {0xbff000001fffffffull,0xbf800000u},{0x380fffffe0000000ull,0x007fffffu},
        {0x36a0000000000000ull,1u},{0x7ff0000000000001ull,0x7f800000u}}}) {
        auto p=initial();Memory mem(24);p.gpr[3]=16;p.fpr[0]=row[0];auto want=mem;want.write(16,4,row[1]);
        run_case(p,p,mem,want,dform(52,0,3,0));
    }
    for(unsigned op:{dform(49,4,0,16),xform(31,4,0,5,567),xform(31,4,3,5,535,true)}){
        auto p=initial();Memory m(32);run_case(p,p,m,m,op,Stop::unsupported);
    }
    auto p=initial();Memory m(32);p.gpr[3]=28;p.gpr[5]=0;
    for(unsigned op:{dform(51,4,3,0),dform(55,4,3,0),xform(31,4,3,5,631),xform(31,4,3,5,759)})
        run_case(p,p,m,m,op,Stop::memory);
    p.fpr[0]=1;p.gpr[3]=16;run_case(p,p,m,m,dform(53,0,3,4),Stop::model_limit);
}
void fp_moves_compare(){
    constexpr U infinity=0x7ff0000000000000ull;
    constexpr U vals[]={0,sign64,1,sign64|1,0x0010000000000000ull,0x7fefffffffffffffull,
        0x3ff0000000000000ull,0xbff0000000000000ull,infinity,sign64|infinity,
        infinity|0x0008000000000123ull,infinity|1,sign64|infinity|1};
    for(unsigned xo:{72u,40u,264u,136u})for(U x:vals)for(bool rc:{false,true})for(unsigned rt:{0u,7u}){
        auto p=initial();Memory m(8);p.fpr[7]=x;p.fpscr=0xa0002000u;auto want=p;
        want.fpr[rt]=xo==72?x:xo==40?x^sign64:xo==264?x&~sign64:x|sign64;
        if(rc)want.cr=(want.cr&0xf0ffffffu)|0x0a000000u;
        run_case(p,want,m,m,xform(63,rt,0,7,xo,rc));
    }
    for(bool ordered:{false,true})for(unsigned bf=0;bf<8;++bf)for(U a:vals)for(U b:vals){
        auto p=initial();Memory m(8);p.fpr[3]=a;p.fpr[5]=b;p.fpscr=0x00070000u;auto want=p;
        const bool na=(a&~sign64)>infinity,nb=(b&~sign64)>infinity,n=na||nb;
        const unsigned c=n?1u:(std::bit_cast<double>(a)==std::bit_cast<double>(b))?2u:
            std::bit_cast<double>(a)<std::bit_cast<double>(b)?8u:4u;
        const unsigned exc=((na&&!(a&0x0008000000000000ull))||(nb&&!(b&0x0008000000000000ull))?snan:0u)|
            (ordered&&n?vc:0u);
        want.fpscr=(p.fpscr&~0xf000u)|(c<<12)|exc|(exc?(fx|vx):0u);
        const unsigned shift=28-4*bf;want.cr=(p.cr&~(15u<<shift))|(c<<shift);
        run_case(p,want,m,m,xform(63,bf<<2,3,5,ordered?32u:0u));
    }
    for(bool rc:{false,true}){
        auto p=initial();Memory m(8);p.fpscr=0;p.fpr[7]=0x12345678a0000000ull;
        auto want=p;want.fpr[7]=0xfff8000000000000ull;if(rc)want.cr&=0xf0ffffffu;
        run_case(p,want,m,m,xform(63,7,0,0,583,rc));
        // Full mtfsf updates fields, recomputes derived VX/FEX from explicit causes.
        p.fpr[7]=0x0000000001000080ull;want=p;want.fpscr=0x61000080u;
        if(rc)want.cr=(want.cr&0xf0ffffffu)|0x06000000u;
        run_case(p,want,m,m,(63u<<26)|(255u<<17)|(7u<<11)|(711u<<1)|unsigned(rc));
        // Write FPSCR field 0: FEX/VX writes alone cannot set those bits.
        p.fpscr=0;want=p;want.fpscr=0x90000000u;
        if(rc)want.cr=(want.cr&0xf0ffffffu)|0x09000000u;
        run_case(p,want,m,m,xform(63,0,0,30,134,rc)); // imm 15
        // MTFSB1 sets a sticky exception and derived invalid summary; MTFSB0 clears causes.
        want=p;want.fpscr=fx|vx|snan;if(rc)want.cr=(want.cr&0xf0ffffffu)|0x0a000000u;
        run_case(p,want,m,m,xform(63,7,0,0,38,rc));
        p.fpscr=fx|vx|snan;want=p;want.fpscr=fx;if(rc)want.cr=(want.cr&0xf0ffffffu)|0x08000000u;
        run_case(p,want,m,m,xform(63,7,0,0,70,rc));
    }
}
unsigned fp_class(unsigned w){
    const auto mag=w&0x7fffffffu;const bool neg=(w>>31)!=0;
    return mag>0x7f800000u?17u:mag==0x7f800000u?(neg?9u:5u):!mag?(neg?18u:2u):
           mag<0x00800000u?(neg?24u:20u):(neg?8u:4u);
}
void fp_multiply(){
    auto verify=[](unsigned a,unsigned b,bool rc,unsigned rt,unsigned old_flags){
        auto p=initial();Memory m(8);p.fpr[3]=promote(a);p.fpr[5]=promote(b);p.fpscr=old_flags;
        const unsigned am=a&0x7fffffffu,bm=b&0x7fffffffu;unsigned word=0,exc=0;bool rounded=false,inexact=false;
        if(am>0x7f800000u||bm>0x7f800000u){
            word=(am>0x7f800000u?a:b)|0x400000u;
            if((am>0x7f800000u&& !(a&0x400000u))||(bm>0x7f800000u&& !(b&0x400000u)))exc=snan;
        }else if((am==0x7f800000u&&!bm)||(bm==0x7f800000u&&!am)){word=0x7fc00000u;exc=imz;}
        else if(am==0x7f800000u||bm==0x7f800000u){word=((a^b)&sign32)|0x7f800000u;}
        else {
            // Every binary32 product is exactly representable in binary64, even the smallest
            // nonzero product; host narrowing is an independent nearest-even oracle.
            const double exact=static_cast<double>(std::bit_cast<float>(a))*static_cast<double>(std::bit_cast<float>(b));
            const float narrow=static_cast<float>(exact);word=std::bit_cast<unsigned>(narrow);
            if(std::isinf(narrow)){exc=ox|xx;inexact=true;}
            else {
                inexact=static_cast<double>(narrow)!=exact;
                rounded=std::abs(static_cast<double>(narrow))>std::abs(exact);
                if(inexact){exc=xx;if(std::abs(exact)<std::numeric_limits<float>::min())exc|=ux;}
            }
        }
        auto want=p;want.fpr[rt]=promote(word);want.fpscr=(old_flags&~0x0007f000u)|exc|
            (unsigned(rounded)<<18)|(unsigned(inexact)<<17)|(fp_class(word)<<12);
        if(exc&~old_flags)want.fpscr|=fx;
        if(exc&(snan|imz))want.fpscr|=vx;
        if(rc)want.cr=(p.cr&0xf0ffffffu)|((want.fpscr>>4)&0x0f000000u);
        run_case(p,want,m,m,xform(59,rt,3,0,(5u<<5)|25u,rc));
    };
    for(unsigned a:patterns)for(unsigned b:patterns)for(bool rc:{false,true})for(unsigned rt:{0u,3u,5u})
        verify(a,b,rc,rt,0);
    std::mt19937 rng(71292);
    for(unsigned i=0;i<25000;++i)verify(static_cast<unsigned>(rng()),static_cast<unsigned>(rng()),i&1u,0,i&2u?fx|vx|snan|xx:0u);
    auto p=initial();Memory m(8);p.fpr[3]=0x3ff0000000000001ull;p.fpr[5]=promote(0x3f800000u);p.fpscr=0;
    const auto op=xform(59,0,3,0,(5u<<5)|25u);
    run_case(p,p,m,m,op,Stop::model_limit);
    p.fpr[3]=promote(0x3f800000u);p.fpscr=1;
    run_case(p,p,m,m,op,Stop::model_limit);
    run_case(p,p,m,m,xform(59,0,3,1,(5u<<5)|25u),Stop::unsupported);
}
// Independent vector element arithmetic uses bit-at-a-time addition/subtraction,
// with clamp from signed/unsigned interpretation before low bits are written.
void vector_ops(){
    constexpr unsigned ops[]={0,64,128,384,512,576,640,768,832,896,1024,1088,1152,1408,1536,1600,1664,1792,1856,1920,1028,1092,1156,1220,1284};
    std::mt19937 rng(48172);
    for(unsigned op:ops)for(unsigned j=0;j<1600;++j){
        auto p=initial();Memory m(8);p.vscr=(j&1?1u:0u)|(j&2?0x10000u:0u);
        for(unsigned i=0;i<16;++i){p.vr[3][i]=static_cast<std::uint8_t>(rng());p.vr[5][i]=static_cast<std::uint8_t>(rng());}
        // Explicit lane boundary bit patterns, including signed min/max and no borrow.
        if(j<8){p.vr[3].fill(j&1?0xffu:0x7fu);p.vr[5].fill(j&2?0x80u:0x01u);}
        unsigned dest=j%3==0?3:j%3==1?5:0;auto want=p;
        const auto a=p.vr[3],b=p.vr[5];
        if(op%64){for(unsigned i=0;i<16;++i){unsigned z=0;for(unsigned bit=0;bit<8;++bit){
            const bool x=(a[i]>>bit)&1u,y=(b[i]>>bit)&1u;
            if(op==1028?x&&y:op==1092?x&&!y:op==1156?x||y:op==1220?x!=y:!x&&!y)z|=1u<<bit;}
            want.vr[dest][i]=static_cast<std::uint8_t>(z);}}
        else {
            const unsigned width=(op==384||op==1408)?32u:8u<<((op>>6)&3u);
            const bool sub=op>=1024;const unsigned kind=(op>>8)&3u;
            for(unsigned off=0;off<128;off+=width){
                // Assemble lane using guest MSB-first bit walk.
                U x=0,y=0;for(unsigned bit=0;bit<width;++bit){const unsigned pos=off+bit;
                    x=x*2+((a[pos/8]>>(7-pos%8))&1u); y=y*2+((b[pos/8]>>(7-pos%8))&1u);}
                const U mask=(U{1}<<width)-1;
                U z=0,cy=sub?1u:0u;const U y2=sub?y^mask:y;
                for(unsigned bit=0;bit<width;++bit){const auto s=((x>>bit)&1u)+((y2>>bit)&1u)+cy;z|=(s&1u)<<bit;cy=s/2;}
                if(kind==1)z=cy;
                else if(kind==2){const bool clipped=sub?!cy:cy;if(clipped){z=sub?0:mask;want.vscr|=1;}}
                else if(kind==3){const U h=U{1}<<(width-1);const bool clipped=((x^y2)&h)==0&&((x^z)&h)!=0;
                    if(clipped){z=(x&h)?h:h-1;want.vscr|=1;}}
                for(unsigned bit=0;bit<width;++bit){const auto pos=off+bit;const auto maskb=1u<<(7-pos%8);
                    auto &v=want.vr[dest][pos/8];v=static_cast<std::uint8_t>((v&~maskb)|(((z>>(width-1-bit))&1u)?maskb:0u));}
            }
        }
        run_case(p,want,m,m,vxform(dest,3,5,op));
    }
    auto p=initial();Memory m(8);p.vscr=0x10001u;auto want=p;want.vr[7]={};want.vr[7][13]=1;want.vr[7][15]=1;
    run_case(p,want,m,m,vxform(7,0,0,1540));
    p.vr[7].fill(0xff);want=p;want.vscr=0x10001u;run_case(p,want,m,m,vxform(0,0,7,1604));
    p.vr[7]={};want=p;want.vscr=0;run_case(p,want,m,m,vxform(0,0,7,1604));
    // Reserved forms cannot alias into supported encodings.
    for(unsigned op:{vxform(7,1,0,1540),vxform(7,0,7,1604),vxform(0,3,5,1),vxform(0,3,5,320)})
        run_case(p,p,m,m,op,Stop::unsupported);
}
void vector_memory(){
    for(unsigned xo:{7u,39u,71u,103u,359u,135u,167u,199u,231u,487u})for(unsigned off=0;off<16;++off)for(unsigned ra:{0u,4u}){
        auto p=initial();Memory m(128);for(unsigned i=8;i<128;++i)m.write(i,1,(i*17u+9u)&255u);
        const bool wide=xo==103||xo==359||xo==231||xo==487;
        const bool load=xo==7||xo==39||xo==71||xo==103||xo==359;
        unsigned width=wide?16u:xo==7||xo==135?1u:xo==39||xo==167?2u:4u;
        p.gpr[ra]=32;p.gpr[5]=(ra?32u:64u)+off;
        const auto ea=((ra?p.gpr[ra]:0)+p.gpr[5])/width*width,index=ea%16;
        auto want=p;auto after=m;
        if(load){want.vr[7]={};for(unsigned j=0;j<width;++j)want.vr[7][index+j]=static_cast<std::uint8_t>(m.read(ea+j,1));}
        else for(unsigned j=0;j<width;++j)after.write(ea+j,1,p.vr[7][index+j]);
        run_case(p,want,m,after,xform(31,7,ra,5,xo));
        run_case(p,p,m,m,xform(31,7,ra,5,xo,true),Stop::unsupported);
    }
    // No partial write, no register change on inaccessible aligned memory region.
    auto p=initial();Memory m(30);p.gpr[3]=16;p.gpr[5]=15;
    for(unsigned xo:{103u,359u,231u,487u,71u,199u})run_case(p,p,m,m,xform(31,7,3,5,xo),Stop::memory);
}
}
int main(){try{
    static_assert(sizeof(float)==4&&sizeof(double)==8&&std::numeric_limits<float>::is_iec559&&std::numeric_limits<double>::is_iec559);
    fp_load_store();fp_moves_compare();fp_multiply();vector_ops();vector_memory();
    std::cout<<"PPU FP/VMX: "<<cases<<" cases passed (step/run, complete state, memory)\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
