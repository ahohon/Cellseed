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
    std::ifstream file;
    std::istream* input=&std::cin;
    if(argc==2){file.open(argv[1]);if(!file)return 2;input=&file;}
    else if(argc!=1)return 2;
    Spu seed;seed.local=Memory(64);
    for(unsigned i=0;i<64;i+=4)seed.local.write(i,4,0xdeadbeefu+i);
    U a0,a1,b0,b1,r0,r1;unsigned mode,seedbits,alias,ok,f0,f1,cases=0,accepted=0,rejected=0;
    while(*input>>std::hex>>a0>>a1>>b0>>b1>>r0>>r1>>mode>>seedbits>>alias>>ok>>f0>>f1) {
        auto initial=seed;
        const Q status{(mode<<8)|5u,seedbits&0x3f07u,(seedbits>>14)&0x3f07u,0x603};
        for(unsigned n=0;n<128;++n)initial.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
        initial.gpr[17]=status;auto before=initial.gpr;
        auto r=step(initial,op(0x3ba,9,17));
        if(r.reason!=Stop::running||initial.gpr!=before||initial.floating_status()!=status)return 1;
        const unsigned a=5,b=alias>=3?5:6,d=alias==1||alias==4?5:alias==2?6:3;
        initial.gpr[a]=pair(a0,a1);
        if(a==b && initial.gpr[a]!=pair(b0,b1))return 2;
        initial.gpr[b]=pair(b0,b1);before=initial.gpr;
        auto want=before;auto expected_status=status;
        if(ok){want[d]=pair(r0,r1);expected_status[1]|=f0;expected_status[2]|=f1;++accepted;}
        else ++rejected;
        const auto instruction=op(0x2ce,d,a,b);
        initial.pc=0;initial.local.write(0,4,instruction);
        for(bool single:{false,true}){
            auto s=initial;
            r=single?s.step():s.run(1);
            const auto why=ok?(single?Stop::running:Stop::budget):Stop::unsupported;
            if(r.reason!=why||r.pc!=(why==Stop::budget?4u:0u)||r.opcode!=(why==Stop::budget?0u:instruction)||
               s.pc!=(ok?4u:0u)||r.retired!=ok||s.gpr!=want||s.floating_status()!=expected_status) {
                std::cerr<<"DFM mismatch case "<<std::dec<<cases<<" a0/a1/b0/b1 "<<std::hex<<a0<<" "<<a1<<" "<<b0<<" "<<b1
                         <<" mode "<<mode<<" alias "<<alias<<" expected flags "<<expected_status[1]<<" "<<expected_status[2]
                         <<" got "<<s.floating_status()[1]<<" "<<s.floating_status()[2]<<" expected words "<<r0<<" "<<r1<<'\n';
                return 1;
            }
            for(unsigned pos=0;pos<64;pos+=4)
                if(s.local.read(pos,4)!=initial.local.read(pos,4))return 1;
            // Exact +0*+0 through same instruction must retain sticky flags
            // in nearest mode, even after an atomic refusal on other inputs.
            if(!mode){
                s.gpr[20]={};r=step(s,op(0x2ce,20,20,20));
                if(r.reason!=Stop::running||s.gpr[20]!=Q{}||s.floating_status()!=expected_status)return 1;
            }
            r=step(s,op(0x398,30));if(r.reason!=Stop::running||s.gpr[30]!=expected_status)return 1;
        }
        ++cases;
    }
    if(!input->eof()||cases==0)return 2;
    std::cout<<cases<<" two-slice DFM instruction vectors; accepted="<<accepted<<" rejected="<<rejected
             <<"; independent exact integer oracle, FPSCR sticky flags, aliases, full state, atomic refusal\n";
}
