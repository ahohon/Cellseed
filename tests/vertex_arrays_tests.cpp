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
    CHECK(argc==16);
    for(int i=1;i<argc;++i){
        std::ifstream in(argv[i],std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
        Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
        Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
        Lv2Process proc(e.tls);CHECK(proc.enable_rsx_vertex_arrays());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        CHECK(proc.rsx_vertex_arrays()->packets==0 && !proc.rsx_vertex_arrays()->attributes[0].format);
        bool seen=false;Lv2Result r{};
        for(unsigned j=0;j<1000;++j){
            r=proc.run(p,m,1);
            if(!seen && proc.rsx_fifo_stats().publishes==1){
                seen=true;CHECK(m.read(0x60100040,4)==0x1070 && m.read(0x60100044,4)==0x1070 && m.read(0x60100048,4)==0x11223344);
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        const auto& s=*proc.rsx_vertex_arrays();
        if(i==15){
            CHECK(!seen && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(!s.packets && !s.writes);
            CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX);
            for(const auto& a:s.attributes)CHECK(!a.format && !a.offset && !a.capacity);
            continue;
        }
        CHECK(seen && s.packets==6 && s.writes==7);
        constexpr std::uint32_t local=0x0f900000;
        for(unsigned j=0;j<s.attributes.size();++j){
            const auto& a=s.attributes[j];
            if(j==0)CHECK(a.format==0x1032 && a.offset==0x100 && a.element_bytes==12 &&
                          a.stride==16 && a.alignment==4 && a.capacity==1+(local-0x100-12)/16);
            else if(j==1)CHECK(a.format==0x822 && !a.offset && a.element_bytes==8 &&
                               a.stride==8 && a.alignment==4 && !a.capacity);
            else if(j==3)CHECK(a.format==0x1044 && a.offset==0x10c && a.element_bytes==4 &&
                               a.stride==16 && a.alignment==1 && a.capacity==1+(local-0x10c-4)/16);
            else if(j==15)CHECK(a.format==0x412 && a.offset==local-4 && a.element_bytes==4 &&
                                a.stride==4 && a.alignment==4 && a.capacity==1);
            else CHECK(!a.format && !a.offset && !a.capacity);
        }
        const auto& stats=proc.rsx_fifo_stats();
        CHECK(stats.publishes==1 && stats.nops==1 && stats.set_refs==1);
        CHECK(proc.rsx_raster_state()->color_mask==0x01010101 && proc.rsx_raster_state()->packets==1);
        CHECK(proc.rsx_shader_parameters()->input_mask==9 && proc.rsx_shader_parameters()->packets==1);
        const auto& t=*proc.rsx_transform_state();
        CHECK(t.load==6 && t.start==5 && t.packets==2 && t.writes==6 &&
              t.program[5]==(RsxTransformState::Instruction{13,14,15,16}));
        if(i==1)CHECK(r.cpu.reason==Stop::guest_exit && !r.exit_status && !proc.rsx_state_reject());
        else{
            CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(m.read(0x60100044,4)==0x1070 && m.read(0x60100048,4)==0x11223344 &&
                  m.read(0x60100040,4)>0x1070);
            const auto& reject=*proc.rsx_state_reject();
            CHECK(reject.staged_vertex_packets==1 && reject.staged_vertex_writes==1 &&
                  reject.staged_transform_packets==1 && reject.staged_parameter_packets==1 && reject.staged_packets==1);
        }
    }
    std::cout<<"vertex-array transactional checks="<<checks<<" cases=15\n";
}
