#include "cellseed/cpu.hpp"
#include "cellseed/spu_elf.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>
using namespace cellseed;
using U=std::uint32_t;using Q=Spu::Quad;
#define CHECK(e) do{if(!(e)){std::cerr<<"CNTB mismatch line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr U encode(unsigned rt,unsigned ra,unsigned reserved=0){return (0x2b4u<<21)|(reserved<<14)|(ra<<7)|rt;}
constexpr U count_word(U x){
    U result=0;
    for(unsigned b=0;b<4;++b){
        auto v=(x/(1u<<(b*8)))%256u;
        U count=0;for(unsigned i=0;i<8;++i){count+=v%2u;v/=2u;}
        result+=count*(1u<<(b*8));
    }
    return result;
}
int main(int argc,char** argv)try{
    if(argc>3||(argc==3&&std::string_view(argv[2])!="--expect-refusal"))throw std::runtime_error("expected optional pinned original ALU ELF and baseline refusal flag");
    if(argc>=2){
        std::ifstream in(argv[1],std::ios::binary|std::ios::ate);CHECK(in&&in.tellg()==122932);
        std::vector<std::uint8_t> v(122932);in.seekg(0);CHECK(static_cast<bool>(in.read(reinterpret_cast<char*>(v.data()),122932)));
        Spu loaded;auto elf=load_spu_elf(v,loaded.local,SpuElfNoteProfile::legacy_fixed32);CHECK(elf&&elf.entry==0xd0);
        // Execute the real CNTB fragment, with an explicit caller-owned stack
        // and original testInts index, not the preceding unsupported guest.
        constexpr U stack=0x30000,entry=0x9104,pc=0x91a0,target=stack+0x1f80;
        U instruction=0;CHECK(loaded.local.fetch32(pc,instruction)&&instruction==encode(2,2));
        for(unsigned n=0;n<21;++n){
            auto s=loaded;s.pc=entry;s.gpr[1]={stack,0,0,0};
            s.local.write(stack+0xa70,4,n);
            const auto input=static_cast<U>(s.local.read(0x18520+4*n,4));
            const auto prefix=s.run((pc-entry)/4);
            CHECK(prefix.reason==Stop::budget&&prefix.retired==(pc-entry)/4&&s.pc==pc);
            CHECK((s.gpr[2]==Q{input,input,input,input}));
            const auto before=s;auto expected=before.gpr;
            const auto result=count_word(input);
            expected[2]={result,result,result,result};
            auto step=s.step();
            if(argc==3){
                CHECK(step.reason==Stop::unsupported&&!step.retired&&step.pc==pc&&step.opcode==instruction);
                CHECK(s.pc==pc&&s.gpr==before.gpr&&s.floating_status()==before.floating_status()&&s.local.flat_bytes_equal(before.local));
                continue;
            }
            CHECK(step.reason==Stop::running&&step.retired==1&&step.pc==pc&&step.opcode==instruction);
            CHECK(s.pc==pc+4&&s.gpr==expected&&s.floating_status()==before.floating_status()&&s.local.flat_bytes_equal(before.local));
            auto expected_store=s.local;for(unsigned i=0;i<4;++i)expected_store.write(target+4*i,4,result);
            auto store=s.step();CHECK(store.reason==Stop::running&&store.retired==1&&s.pc==pc+8&&s.local.flat_bytes_equal(expected_store));
            CHECK(s.gpr==expected&&s.floating_status()==before.floating_status());
            std::cout<<"cntb    (["<<std::dec<<std::setw(2)<<std::setfill('0')<<n<<"]) ->";
            for(unsigned i=0;i<4;++i)std::cout<<" "<<std::hex<<std::setw(8)<<static_cast<U>(s.local.read(target+4*i,4));
            std::cout<<"\n";
        }
        if(argc==3)std::cout<<"21 genuine fragment reaches CNTB PC0x91a0 opcode0x56800102 after 39 retired each, atomic unsupported refusal\n";
        return 0;
    }
    Spu seed;seed.local=Memory(128);
    for(unsigned i=0;i<128;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    for(unsigned n=0;n<128;++n)seed.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
    seed.gpr[17]={0x0f07,0x3f07,0x2d05,0x603};
    seed.local.write(0,4,(0x3bau<<21)|(17<<7)|9);
    CHECK(seed.step().reason==Stop::running&&seed.floating_status()==seed.gpr[17]);
    std::size_t cases=0,refused=0;
    auto check=[&](unsigned rt,unsigned ra,unsigned reserved,Q q){
        auto initial=seed;initial.gpr[ra]=q;initial.pc=4;const auto code=encode(rt,ra,reserved);initial.local.write(4,4,code);
        auto expected=initial.gpr;
        if(!reserved)for(unsigned i=0;i<4;++i)expected[rt][i]=count_word(q[i]);
        for(bool single:{false,true}){
            auto s=initial;
            auto zero=s.run(0);CHECK(zero.reason==Stop::budget&&!zero.retired&&s.pc==4&&s.gpr==initial.gpr&&s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local));
            auto r=single?s.step():s.run(1);
            if(reserved)CHECK(r.reason==Stop::unsupported&&!r.retired&&r.pc==4&&r.opcode==code&&s.pc==4);
            else CHECK(r.reason==(single?Stop::running:Stop::budget)&&r.retired==1&&r.pc==(single?4u:8u)&&r.opcode==(single?code:0u)&&s.pc==8);
            CHECK(s.gpr==expected&&s.floating_status()==initial.floating_status()&&s.local.flat_bytes_equal(initial.local)&&!s.sfx_reserved_input_experimental_used());
        }
        if(reserved)++refused;else ++cases;
    };
    // Sweep each input byte, independent neighboring bytes and all byte positions;
    // sweep every source/destination pair including exact aliases.
    for(unsigned x=0;x<256;++x)for(unsigned b=0;b<16;++b){
        Q q{};for(unsigned i=0;i<16;++i)q[i/4]|=((x+i*61u-b*61u)&255u)<<(24-8*(i%4));
        for(unsigned r=0;r<4;++r)check((x+b+r)%128,(x+b+2*r)%128,0,q);
    }
    Q q{0x0001feff,0xaacc55aa,0x01020408,0x10204080};
    for(unsigned ra=0;ra<128;++ra)for(unsigned rt=0;rt<128;++rt)check(rt,ra,0,q);
    for(unsigned reserved=1;reserved<128;++reserved)for(unsigned ra=0;ra<128;++ra){check(ra,ra,reserved,q);check((ra+1)%128,ra,reserved,q);}
    std::cout<<"CNTB "<<cases<<" independent vectors, "<<refused<<" reserved-field atomic refusals; full register/FPSCR/PC/LS step/run/budget\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
