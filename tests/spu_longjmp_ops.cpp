#include "cellseed/cpu.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace cellseed;
using Q=Spu::Quad;
#define CHECK(e) do {if(!(e)){std::cerr<<"SPU ops check failed at line "<<__LINE__<<'\n';std::exit(1);}}while(false)
static void run(Spu& s,std::uint32_t word) {
    s.pc=0;s.local.write(0,4,word);
    auto r=s.step();CHECK(r.reason==Stop::running && r.retired==1 && s.pc==4);
}
static unsigned rr(unsigned op,unsigned dst,unsigned a,unsigned b){return(op<<21)|(b<<14)|(a<<7)|dst;}
int main(){
    Spu s;
    const Q original={0,0x1234fedc,0x80000000,0xffffffff}, other={1,0x98760001,0x7fffffff,0};
    for(unsigned imm=0;imm<1024;++imm){
        const unsigned sx=imm>=512?0xfffffc00u+imm:imm;
        for(unsigned dst:{3u,76u})for(auto op:{0x04u,0x7cu}){
            Q a={sx,~sx,0,0xffffffff};
            s.gpr[76]=a;run(s,(op<<24)|(imm<<14)|(76u<<7)|dst);
            for(unsigned lane=0;lane<4;++lane){
                const auto exp=op==4?(a[lane]|sx):(a[lane]==sx?0xffffffffu:0u);
                CHECK(s.gpr[dst][lane]==exp);
            }
        }
    }
    for(unsigned op:{0x040u,0x0c1u})for(unsigned b:{76u,77u})for(unsigned dst:{3u,76u,77u}){
        s.gpr[76]=original;s.gpr[77]=other;
        const Q a=s.gpr[76],v=s.gpr[b];
        run(s,rr(op,dst,76,b));
        for(unsigned j=0;j<4;++j)CHECK(s.gpr[dst][j]==(op==0x040?(v[j]-a[j]):(v[j]&a[j])));
    }
    std::array<std::uint8_t,16> bytes{};
    for(unsigned i=0;i<16;++i)bytes[i]=static_cast<std::uint8_t>(i*13+1);
    auto pack=[](const auto& v){
        Q q{};for(unsigned i=0;i<16;++i)q[i/4]=(q[i/4]<<8)|v[i];return q;
    };
    for(unsigned i7=0;i7<128;++i7)for(unsigned dst:{3u,127u}){
        auto rotated=bytes;
        std::rotate(rotated.begin(),rotated.begin()+static_cast<int>(i7%16),rotated.end());
        s.gpr[127]=pack(bytes);run(s,rr(0x1fc,dst,127,i7));
        CHECK(s.gpr[dst]==pack(rotated));
    }
    // Register-count rotation: independent byte-array oracle, all counts,
    // unrelated high and lane bits, all source/destination alias patterns.
    unsigned rotate_cases=0;
    Spu seed;seed.local=Memory(64);
    for(unsigned i=0;i<64;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(unsigned n=0;n<128;++n)for(unsigned j=0;j<4;++j)
        seed.gpr[n][j]=0x12345678u*n+0x9abcdef0u*j;
    seed.gpr[7]={0x0f07,0x3f07,0x3f07,0x0f07};
    run(seed,0x77400380u); // FSCRWR
    CHECK(seed.floating_status()==seed.gpr[7]);
    for(unsigned count=0;count<16;++count)for(unsigned salt=0;salt<16;++salt)
        for(unsigned alias=0;alias<5;++alias){
            auto initial=seed;
            unsigned a=76,b=77,dst=3;
            if(alias==1)dst=a;
            if(alias==2)dst=b;
            if(alias==3)b=a;
            if(alias==4)b=dst=a;
            initial.gpr[b]={((salt*0x12345670u) | count),~count,salt+7,count^9};
            auto old=initial.gpr;
            auto oracle=bytes;
            for(unsigned k=0;k<16;++k)
                oracle[k]=static_cast<std::uint8_t>(old[a][k/4]>>(24-8*(k%4)));
            std::rotate(oracle.begin(),oracle.begin()+count,oracle.end());
            old[dst]=pack(oracle);
            const auto code=rr(0x1dc,dst,a,b);
            initial.pc=0;initial.local.write(0,4,code);
            for(bool single:{false,true}){
                auto m=initial;
                const auto res=single?m.step():m.run(1);
                CHECK(res.reason==(single?Stop::running:Stop::budget)&&res.retired==1&&m.pc==4);
                CHECK(m.gpr==old && m.floating_status()==initial.floating_status());
                for(unsigned pos=0;pos<64;pos+=4)CHECK(m.local.read(pos,4)==initial.local.read(pos,4));
            }
            ++rotate_cases;
        }
    std::cout<<"SPU ROTQBY: "<<rotate_cases<<" full-state cases passed (step/run, all counts, aliases)\n";
    for(unsigned mask=0;mask<=0xffff;++mask){
        run(s,0x32800000u|(mask<<7)|3u);
        // Reconstruct the mask in architectural (MSB byte first) order.
        unsigned recovered=0;
        for(auto word:s.gpr[3])for(unsigned j=0;j<4;++j){
            const auto part=(word>>(24-8*j))&0xffu;
            CHECK(part==0 || part==0xff);
            recovered=(recovered<<1)|(part==0xff?1u:0u);
        }
        CHECK(recovered==mask);
    }
    // Neighbouring nonimplemented opcode (bit-shift-count ROTQBYBI) must not be accepted.
    s.pc=0;s.local.write(0,4,rr(0x1cc,3,76,77));auto before=s.gpr;
    auto r=s.step();CHECK(r.reason==Stop::unsupported && !r.retired && s.pc==0 && s.gpr==before);
    std::cout<<"SPU six-op regression: all FSMBI masks, all I7/I10 fields, aliases and overflow passed\n";
}
