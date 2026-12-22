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
    CHECK(argc==14);
    for(int i=1;i<argc;++i){
        std::ifstream in(argv[i],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
        Lv2Process proc(e.tls);CHECK(proc.enable_rsx_fragment_binding());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        CHECK(proc.rsx_fragment_binding()->packets==0 && !proc.rsx_fragment_binding()->address);
        bool seen=false;Lv2Result r{};
        for(unsigned j=0;j<1000;++j){
            r=proc.run(p,m,1);
            if(!seen && proc.rsx_fifo_stats().publishes==1){
                seen=true;CHECK(m.read(0x60100040,4)==0x106c && m.read(0x60100044,4)==0x106c && m.read(0x60100048,4)==0x11223344);
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        const auto& s=*proc.rsx_fragment_binding();
        if(i==13){
            CHECK(!seen && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(!s.packets && !s.writes && !s.address && !s.local_offset && !s.control);
            CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX);
            continue;
        }
        CHECK(seen && s.packets==4 && s.writes==4 && s.address==0xf8fff01 && s.local_offset==0xf8fff00 &&
              s.control==0x02000440);
        const auto& stats=proc.rsx_fifo_stats();
        CHECK(stats.publishes==1 && stats.nops==1 && stats.set_refs==1);
        CHECK(proc.rsx_raster_state()->color_mask==0x01010101 && proc.rsx_raster_state()->packets==1);
        CHECK(proc.rsx_shader_parameters()->input_mask==9 && proc.rsx_shader_parameters()->packets==1);
        const auto& t=*proc.rsx_transform_state();CHECK(t.load==6 && t.start==5 && t.packets==2 && t.writes==6);
        CHECK(t.program[5]==(RsxTransformState::Instruction{13,14,15,16}));
        const auto& arrays=*proc.rsx_vertex_arrays();
        CHECK(arrays.packets==2 && arrays.writes==2 && arrays.attributes[0].format==0x1032 && arrays.attributes[0].offset==0x100);
        if(i==1)CHECK(r.cpu.reason==Stop::guest_exit && !r.exit_status && !proc.rsx_state_reject());
        else{
            CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(m.read(0x60100044,4)==0x106c && m.read(0x60100048,4)==0x11223344 &&
                  m.read(0x60100040,4)>0x106c);
            const auto& reject=*proc.rsx_state_reject();
            CHECK(reject.staged_fragment_packets==1 && reject.staged_fragment_writes==1 &&
                  reject.staged_vertex_packets==1 && reject.staged_transform_packets==1 &&
                  reject.staged_parameter_packets==1 && reject.staged_packets==1);
        }
    }
    std::cout<<"fragment binding transactional checks="<<checks<<" cases=13\n";
}
