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
    CHECK(argc==13);
    for(int i=1;i<argc;++i){
        std::ifstream in(argv[i],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
        Lv2Process proc(e.tls);CHECK(proc.enable_rsx_transform_state());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        CHECK(proc.rsx_transform_state()->packets==0 && !proc.rsx_transform_state()->load);
        bool seen=false;Lv2Result r{};
        for(unsigned j=0;j<1000;++j){
            r=proc.run(p,m,1);
            if(!seen && proc.rsx_fifo_stats().publishes==1){
                seen=true;CHECK(m.read(0x60100040,4)==0x1098 && m.read(0x60100044,4)==0x1098 && m.read(0x60100048,4)==0x11223344);
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        const auto& s=*proc.rsx_transform_state();
        if(i==12){
            CHECK(!seen && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(!s.load && !s.start && !s.writes && !s.uploaded_instructions);
            CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX);
            for(const auto& slot:s.program)CHECK(!slot);
            continue;
        }
        CHECK(seen && s.packets==8 && s.writes==25 && s.uploaded_instructions==5 && s.load==7 && s.start==6);
        for(unsigned j=0;j<s.program.size();++j){
            if(j==5)CHECK(s.program[j]==(RsxTransformState::Instruction{1,2,3,4}));
            else if(j==6)CHECK(s.program[j]==(RsxTransformState::Instruction{17,18,19,20}));
            else if(j==7)CHECK(s.program[j]==(RsxTransformState::Instruction{9,10,11,12}));
            else if(j==543)CHECK(s.program[j]==(RsxTransformState::Instruction{13,14,15,16}));
            else CHECK(!s.program[j]);
        }
        const auto& stats=proc.rsx_fifo_stats();
        CHECK(stats.publishes==1 && stats.nops==1 && stats.set_refs==1);
        CHECK(proc.rsx_raster_state()->color_mask==0x01010101 && proc.rsx_raster_state()->packets==1);
        if(i==1)CHECK(r.cpu.reason==Stop::guest_exit && !r.exit_status && !proc.rsx_state_reject());
        else{
            CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(m.read(0x60100044,4)==0x1098 && m.read(0x60100048,4)==0x11223344 &&
                  m.read(0x60100040,4)>0x1098);
            const auto& reject=*proc.rsx_state_reject();
            CHECK(reject.staged_transform_packets>=2 && reject.staged_transform_writes>=5 &&
                  reject.staged_packets==1 && reject.staged_writes==1);
        }
    }
    std::cout<<"transform-state transactional checks="<<checks<<" cases=12\n";
}
