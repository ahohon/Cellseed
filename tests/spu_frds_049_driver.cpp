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
    U a0,a1;unsigned r0,r1,mode,seedbits,alias,rb,ok,f0,f1,cases=0,accepted=0,rejected=0;
    while(*input>>std::hex>>a0>>a1>>r0>>r1>>mode>>seedbits>>alias>>rb>>ok>>f0>>f1) {
        auto initial=seed;
        const Q status{(mode<<8)|5u,seedbits&0x3f07u,(seedbits>>14)&0x3f07u,0x603};
        for(unsigned n=0;n<128;++n)initial.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
        initial.gpr[17]=status;auto before=initial.gpr;
        auto r=step(initial,op(0x3ba,9,17));
        if(r.reason!=Stop::running||initial.gpr!=before||initial.floating_status()!=status)return 1;
        const unsigned a=5,d=alias?5:3;
        initial.gpr[a]=pair(a0,a1);before=initial.gpr;
        auto want=before;auto expected_status=status;
        if(ok){want[d]={r0,0,r1,0};expected_status[1]|=f0;expected_status[2]|=f1;++accepted;}
        else ++rejected;
        const auto instruction=op(0x3b9,d,a,rb);
        initial.pc=0;initial.local.write(0,4,instruction);
        for(bool single:{false,true}){
            auto s=initial;
            r=single?s.step():s.run(1);
            const auto why=ok?(single?Stop::running:Stop::budget):Stop::unsupported;
            if(r.reason!=why||r.pc!=(why==Stop::budget?4u:0u)||r.opcode!=(why==Stop::budget?0u:instruction)||
               s.pc!=(ok?4u:0u)||r.retired!=ok||s.gpr!=want||s.floating_status()!=expected_status) {
                std::cerr<<"FRDS mismatch case "<<std::dec<<cases<<" a0/a1 "<<std::hex<<a0<<" "<<a1
                         <<" mode "<<mode<<" alias "<<alias<<" reserved "<<rb<<" expected flags "<<expected_status[1]<<" "<<expected_status[2]
                         <<" got "<<s.floating_status()[1]<<" "<<s.floating_status()[2]<<" expected words "<<r0<<" "<<r1<<'\n';
                return 1;
            }
            for(unsigned pos=0;pos<64;pos+=4)
                if(s.local.read(pos,4)!=initial.local.read(pos,4))return 1;
            if(!mode){
                s.gpr[20]={};r=step(s,op(0x3b9,20,20));
                if(r.reason!=Stop::running||s.gpr[20]!=Q{}||s.floating_status()!=expected_status)return 1;
            }
            r=step(s,op(0x398,30));if(r.reason!=Stop::running||s.gpr[30]!=expected_status)return 1;
        }
        ++cases;
    }
    if(!input->eof()||cases==0)return 2;
    std::cout<<cases<<" two-slice FRDS instruction vectors; accepted="<<accepted<<" rejected="<<rejected
             <<"; independent exact integer oracle, FPSCR sticky flags, aliases, full state, atomic refusal\n";
}
