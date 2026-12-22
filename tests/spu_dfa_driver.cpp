#include "cellseed/cpu.hpp"
#include <cstdint>
#include <iostream>

using namespace cellseed;using Q=Spu::Quad;using U=std::uint64_t;
constexpr auto op(unsigned code,unsigned rt,unsigned ra=0,unsigned rb=0){return code<<21|rb<<14|ra<<7|rt;}
constexpr Q pair(U a,U b){return {static_cast<std::uint32_t>(a>>32),static_cast<std::uint32_t>(a),
                                  static_cast<std::uint32_t>(b>>32),static_cast<std::uint32_t>(b)};}
Result step(Spu& s,std::uint32_t word){s.pc=0;s.local.write(0,4,word);return s.step();}
int main(){
    Spu s;Q zero{};if(s.floating_status()!=zero)return 1;
    const Q mask{0x0f07,0x3f07,0x3f07,0x0f07};
    // All 128 input bits, including unused, checked by independent linear bit sets.
    for(unsigned n=0;n<128;++n) {
        Q val{},want{};val[n/32]=1u<<(31-(n%32));
        const auto in=[&](unsigned a,unsigned b){return n>=a&&n<=b;};
        if(in(20,23)||in(29,31)||in(50,55)||in(61,63)||in(82,87)||in(93,95)||in(116,119)||in(125,127))want=val;
        s.gpr[5]=val;auto old=s.gpr;
        if(step(s,op(0x3ba,5,5)).reason!=Stop::running||s.gpr!=old)return 1;
        old[7]=want;if(step(s,op(0x398,7)).reason!=Stop::running||s.gpr!=old||s.floating_status()!=want)return 1;
    }
    for(auto raw:{op(0x398,3,1),op(0x398,3,0,1),op(0x3ba,17,5,1)}) {
        auto regs=s.gpr;auto status=s.floating_status();auto r=step(s,raw);
        if(r.reason!=Stop::unsupported||r.retired||s.pc||s.gpr!=regs||s.floating_status()!=status)return 1;
    }
    U a0,a1,b0,b1,r0,r1;unsigned mode,seed,alias,ok,f0,f1,cases=0;
    while(std::cin>>std::hex>>a0>>a1>>b0>>b1>>r0>>r1>>mode>>seed>>alias>>ok>>f0>>f1) {
        Q status{(mode<<8)|5u,seed&mask[1],(seed>>14)&mask[2],0x603};
        for(unsigned n=0;n<128;++n)s.gpr[n]={0x7124d340u^n,n*0x103fu,~n,n+999u};
        s.gpr[17]=status;auto before=s.gpr;
        auto r=step(s,op(0x3ba,9,17));if(r.reason!=Stop::running||s.gpr!=before||s.floating_status()!=status)return 1;
        const unsigned a=5,b=alias>=3?5:6,d=alias==1||alias==4?5:alias==2?6:3;
        s.gpr[a]=pair(a0,a1);
        if(a==b && s.gpr[a]!=pair(b0,b1))return 2;
        s.gpr[b]=pair(b0,b1);before=s.gpr;
        auto want=before;auto expected_status=status;
        if(ok){want[d]=pair(r0,r1);expected_status[1]|=f0;expected_status[2]|=f1;}
        const auto instruction=op(0x2cc,d,a,b);
        r=step(s,instruction);
        if(r.reason!=(ok?Stop::running:Stop::unsupported)||r.pc!=0||r.opcode!=instruction||s.pc!=(ok?4u:0u)||
           r.retired!=ok||s.gpr!=want||s.floating_status()!=expected_status) {
            std::cerr<<"DFA mismatch case "<<std::dec<<cases<<" a0/a1/b0/b1 "<<std::hex<<a0<<" "<<a1<<" "<<b0<<" "<<b1
                     <<" mode "<<mode<<" alias "<<alias<<" expected flags "<<expected_status[1]<<" "<<expected_status[2]
                     <<" got "<<s.floating_status()[1]<<" "<<s.floating_status()[2]<<" expected words "<<r0<<" "<<r1<<"\n";
            return 1;
        }
        // A subsequent exact DFA on +0 must retain sticky flags, then fscrrd
        // must expose them to the guest. Also check unchanged denied-mode state.
        if(!mode){
            s.gpr[20]={};r=step(s,op(0x2cc,20,20,20));
            if(r.reason!=Stop::running||s.gpr[20]!=zero||s.floating_status()!=expected_status)return 1;
        }
        r=step(s,op(0x398,30));if(r.reason!=Stop::running||s.gpr[30]!=expected_status)return 1;
        ++cases;
    }
    if(!std::cin.eof()||cases==0)return 2;
    std::cout<<cases<<" two-slice DFA instruction vectors; independent exact integer oracle, FPSCR mask, "
             <<"sticky flags, aliases, atomic rejection\n";
}
