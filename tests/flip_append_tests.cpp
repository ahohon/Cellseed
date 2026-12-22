#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
unsigned checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
int main(int argc,char** argv){
    CHECK(argc==7);
    for(int i=1;i<argc;++i){
        std::ifstream in(argv[i],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
        Lv2Process proc(e.tls);CHECK(proc.enable_flip_append());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        unsigned steps=0;
        while(++steps<1000){
            const auto* imp=proc.imports().at_trap(p.pc);
            if(imp && imp->nid==0x21397818)break;
            CHECK(proc.run(p,m,1).cpu.reason==Stop::budget);
        }
        CHECK(steps<1000 && proc.gcm_first_segment());
        const auto g=*proc.gcm_first_segment();const auto curr=m.read(g.context+8,4);
        CHECK(m.read(curr,4)==0xface1234 && m.read(curr+4,4)==0xface1234);
        auto r=proc.run(p,m,1).cpu;
        if(i==1){
            CHECK(r.reason==Stop::budget && m.read(curr,4)==0x4feac && m.read(curr+4,4)==0 &&
                  m.read(g.context+8,4)==curr+8 && proc.flip_append()->commands==1 && p.gpr[3]==g.context);
        }else{
            CHECK(r.reason==Stop::model_limit && m.read(curr,4)==0xface1234 && m.read(curr+4,4)==0xface1234 &&
                  m.read(g.context+8,4)==curr && proc.flip_append()->commands==0);
        }
        CHECK(m.read(0x60100040,4)==0x1000 && m.read(0x60100044,4)==0x1000 && !proc.rsx_fifo_stats().publishes);
    }
    std::cout<<"flip append guest memory atomic checks="<<checks<<" cases=6\n";
}
