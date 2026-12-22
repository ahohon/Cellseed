#include "cellseed/cpu.hpp"
#include <cstdint>
#include <iostream>
#include <fstream>
using namespace cellseed;using Q=Spu::Quad;using U=std::uint64_t;
constexpr auto op(unsigned code,unsigned rt,unsigned ra=0,unsigned rb=0){return code<<21|rb<<14|ra<<7|rt;}
constexpr Q pair(U a,U b){return {static_cast<std::uint32_t>(a>>32),static_cast<std::uint32_t>(a),
                                  static_cast<std::uint32_t>(b>>32),static_cast<std::uint32_t>(b)};}
Result step(Spu& s,std::uint32_t word){s.pc=0;s.local.write(0,4,word);return s.step();}
int main(int argc,char** argv){
    std::ifstream file;std::istream* input=&std::cin;
    if(argc==2){file.open(argv[1]);if(!file)return 2;input=&file;}else if(argc!=1)return 2;
    Spu seed, opt(SpuFesdNanProfile::canonicalize_positive_quiet_nan), experimental(SpuFesdNanProfile::canonicalize_positive_nan), negative(SpuFesdNanProfile::canonicalize_positive_nan_and_negative_quiet_payload), canonical(SpuFesdNanProfile::canonicalize_positive_nan_and_negative_quiet), all_nan(SpuFesdNanProfile::canonicalize_all_nan);
    seed.local=Memory(64);opt.local=Memory(64);experimental.local=Memory(64);negative.local=Memory(64);canonical.local=Memory(64);all_nan.local=Memory(64);
    for(unsigned i=0;i<64;i+=4){seed.local.write(i,4,0xdeadbeefu+i);opt.local.write(i,4,0xdeadbeefu+i);experimental.local.write(i,4,0xdeadbeefu+i);negative.local.write(i,4,0xdeadbeefu+i);canonical.local.write(i,4,0xdeadbeefu+i);all_nan.local.write(i,4,0xdeadbeefu+i);}
    unsigned a0,ignore0,a1,ignore1,mode,seedbits,alias,rb,ok,policy,nan0,nan1,cases=0,accepted=0,rejected=0;
    U r0,r1;
    while(*input>>std::hex>>a0>>ignore0>>a1>>ignore1>>r0>>r1>>mode>>seedbits>>alias>>rb>>ok>>policy>>nan0>>nan1) {
        if(policy>5||(nan0!=0&&nan0!=0x200&&nan0!=0x600)||(nan1!=0&&nan1!=0x200&&nan1!=0x600))return 2;
        auto initial=policy==5?all_nan:policy==4?canonical:policy==3?negative:policy==2?experimental:policy==1?opt:seed;
        const Q status{(mode<<8)|5u,seedbits&0x3f07u,(seedbits>>14)&0x3f07u,0x603};
        for(unsigned n=0;n<128;++n)initial.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
        initial.gpr[17]=status;auto before=initial.gpr;
        auto r=step(initial,op(0x3ba,9,17));
        if(r.reason!=Stop::running||initial.gpr!=before||initial.floating_status()!=status)return 1;
        const unsigned a=5,d=alias?5:3;
        initial.gpr[a]={a0,ignore0,a1,ignore1};before=initial.gpr;
        auto want=before;auto expected_status=status;
        if(ok){want[d]=pair(r0,r1);expected_status[1]|=nan0;expected_status[2]|=nan1;++accepted;}
        else ++rejected;
        const auto instruction=op(0x3b8,d,a,rb);
        initial.pc=0;initial.local.write(0,4,instruction);
        for(bool single:{false,true}){
            auto s=initial;
            r=single?s.step():s.run(1);
            const auto why=ok?(single?Stop::running:Stop::budget):Stop::unsupported;
            if(r.reason!=why||r.pc!=(why==Stop::budget?4u:0u)||r.opcode!=(why==Stop::budget?0u:instruction)||
               s.pc!=(ok?4u:0u)||r.retired!=ok||s.gpr!=want||s.floating_status()!=expected_status) {
                std::cerr<<"FESD mismatch case "<<std::dec<<cases<<" a0/a1 "<<std::hex<<a0<<" "<<a1
                         <<" mode "<<mode<<" alias "<<alias<<" reserved "<<rb<<" expected words "<<r0<<" "<<r1<<'\n';
                return 1;
            }
            for(unsigned pos=0;pos<64;pos+=4)
                if(s.local.read(pos,4)!=initial.local.read(pos,4))return 1;
            s.gpr[20]={0,0x7f800001u,0,0xff800001u};r=step(s,op(0x3b8,20,20));
            if(r.reason!=Stop::running||s.gpr[20]!=Q{}||s.floating_status()!=expected_status)return 1;
            r=step(s,op(0x398,30));if(r.reason!=Stop::running||s.gpr[30]!=expected_status)return 1;
        }
        ++cases;
    }
    if(!input->eof()||cases==0)return 2;
    std::cout<<cases<<" six-profile two-slice FESD negative-SNaN instruction vectors; accepted="<<accepted<<" rejected="<<rejected
             <<"; independent exact integer oracle, all RN fields, ignored right words, per-slice sticky INV/NAN FPSCR, aliases, full state, atomic refusal\n";
}
