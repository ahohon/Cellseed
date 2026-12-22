#include "cellseed/cpu.hpp"
#include <iostream>
#include <stdexcept>
using namespace cellseed;
using U=std::uint64_t;
using W=std::uint32_t;
#define CHECK(e) do{if(!(e)){std::cerr<<"STWX failure line "<<__LINE__<<'\n';throw std::runtime_error(#e);}}while(false)
constexpr W word(unsigned rs,unsigned ra,unsigned rb,bool rc=false){return (31u<<26)|(rs<<21)|(ra<<16)|(rb<<11)|(151u<<1)|unsigned(rc);}
bool state_equal(const Ppu& a,const Ppu& b){
    return a.gpr==b.gpr&&a.fpr==b.fpr&&a.vr==b.vr&&a.vscr==b.vscr&&a.pc==b.pc&&
        a.lr==b.lr&&a.ctr==b.ctr&&a.cr==b.cr&&a.xer==b.xer&&a.fpscr==b.fpscr;
}
int main()try{
    constexpr unsigned size=128,pc=4;
    std::size_t cases=0,accepted=0,rejected=0;
    for(unsigned rs=0;rs<32;++rs)for(unsigned ra=0;ra<32;++ra)for(unsigned rb=0;rb<32;++rb)
    for(unsigned mode=0;mode<6;++mode){
        Memory initial(size);
        for(unsigned n=0;n<size;++n)initial.write(n,1,(n*19u+31u)&255u);
        Ppu before;before.pc=pc;before.lr=UINT64_MAX;before.ctr=0xaabb998877665544ull;
        before.cr=0x9e37ac6d;before.xer=0xe000007f;before.fpscr=0x80abc123;before.vscr=0x10001;
        for(unsigned n=0;n<32;++n){before.gpr[n]=0x1234fedc80000000ull|(n*0x01010101u);before.fpr[n]=UINT64_MAX-n;
            for(unsigned k=0;k<16;++k)before.vr[n][k]=static_cast<std::uint8_t>(n*17+k);}
        const U ea=std::array<U,6>{64,67,124,126,UINT64_MAX-1,4}[mode];
        const U address=(ra!=0&&ra==rb)?ea&~U{1}:ea;
        // Solve address operands independently, including 64-bit wrap and
        // r0 as an ordinary RB/RS but a literal zero for RA.
        if(ra==0)before.gpr[rb]=address;
        else if(ra==rb)before.gpr[ra]=(address/2)|(U{1}<<63);
        else{before.gpr[ra]=UINT64_MAX-0x12345678;before.gpr[rb]=address-before.gpr[ra];}
        const auto src=before.gpr[rs];
        for(bool reserved:{false,true}){
            const auto code=word(rs,ra,rb,reserved);initial.write(pc,4,code);
            Memory actual=initial,expected=initial;
            auto cpu=before,want=before;
            const bool valid=!reserved&&address<=size-4;
            if(valid){
                // Independent byte construction, not Memory::write(width4).
                for(unsigned n=0;n<4;++n)expected.write(address+n,1,(src>>(24-8*n))&255u);
                want.pc+=4;
            }
            const auto z=cpu.run(actual,0);
            CHECK(z.reason==Stop::budget&&!z.retired&&z.pc==pc&&state_equal(cpu,before));
            const auto r=cpu.step(actual);
            CHECK(r.reason==(valid?Stop::running:reserved?Stop::unsupported:Stop::memory)&&r.retired==unsigned(valid)&&r.pc==pc&&r.opcode==code&&state_equal(cpu,want));
            for(unsigned i=0;i<size;++i)CHECK(actual.read(i,1)==expected.read(i,1));
            cpu=before;actual=initial;
            const auto run=cpu.run(actual,1);
            CHECK(run.reason==(valid?Stop::budget:reserved?Stop::unsupported:Stop::memory)&&run.retired==unsigned(valid)&&state_equal(cpu,want));
            for(unsigned i=0;i<size;++i)CHECK(actual.read(i,1)==expected.read(i,1));
            ++cases;if(valid)++accepted;else ++rejected;
        }
    }
    std::cout<<"PPU STWX: "<<cases<<" complete-state vectors; accepted="<<accepted<<" rejected="<<rejected
             <<"; all register combinations, reserved Rc, big-endian low word, unaligned/cross-end/wrap/self-overwrite, step/run atomicity\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
