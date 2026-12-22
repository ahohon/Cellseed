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
        Lv2Process proc(e.tls);CHECK(proc.enable_rsx_shader_parameters());
        CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
        CHECK(proc.rsx_shader_parameters()->packets==0 && !proc.rsx_shader_parameters()->constant_load);
        bool seen=false;Lv2Result r{};
        for(unsigned j=0;j<1000;++j){
            r=proc.run(p,m,1);
            if(!seen && proc.rsx_fifo_stats().publishes==1){
                seen=true;CHECK(m.read(0x60100040,4)==0x10a4 && m.read(0x60100044,4)==0x10a4 && m.read(0x60100048,4)==0x11223344);
            }
            if(r.cpu.reason!=Stop::budget)break;
        }
        const auto& s=*proc.rsx_shader_parameters();
        if(i==13){
            CHECK(!seen && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(!s.constant_load && !s.input_mask && !s.output_mask && !s.requested_timeout && !s.writes && !s.uploaded_constants);
            CHECK(m.read(0x60100044,4)==0x1000 && m.read(0x60100048,4)==UINT32_MAX);
            for(const auto& slot:s.constants)CHECK(!slot);
            continue;
        }
        CHECK(seen && s.packets==7 && s.writes==21 && s.uploaded_constants==4 && s.constant_load==467 &&
              s.input_mask==9 && s.output_mask==0x25 && s.requested_timeout==0x20ffff);
        for(unsigned j=0;j<s.constants.size();++j){
            if(j==256)CHECK(s.constants[j]==(RsxShaderParameters::Constant{0x80000000,0x7fc01234,0x3f800000,0}));
            else if(j==257)CHECK(s.constants[j]==(RsxShaderParameters::Constant{5,6,7,8}));
            else if(j==467)CHECK(s.constants[j]==(RsxShaderParameters::Constant{9,10,11,12}));
            else CHECK(!s.constants[j]);
        }
        const auto& stats=proc.rsx_fifo_stats();
        CHECK(stats.publishes==1 && stats.nops==1 && stats.set_refs==1);
        CHECK(proc.rsx_raster_state()->color_mask==0x01010101 && proc.rsx_raster_state()->packets==1);
        const auto& t=*proc.rsx_transform_state();
        CHECK(t.load==6 && t.start==5 && t.packets==2 && t.writes==6 &&
              t.program[5]==(RsxTransformState::Instruction{13,14,15,16}));
        if(i==1)CHECK(r.cpu.reason==Stop::guest_exit && !r.exit_status && !proc.rsx_state_reject());
        else{
            CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
            CHECK(m.read(0x60100044,4)==0x10a4 && m.read(0x60100048,4)==0x11223344 &&
                  m.read(0x60100040,4)>0x10a4);
            const auto& reject=*proc.rsx_state_reject();
            CHECK(reject.staged_parameter_packets>=2 && reject.staged_parameter_writes>=6 &&
                  reject.staged_transform_packets==1 && reject.staged_packets==1);
        }
    }
    std::cout<<"shader-parameters transactional checks="<<checks<<" cases=13\n";
}
