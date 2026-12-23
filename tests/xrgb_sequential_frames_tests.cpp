#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
std::uint64_t checks=0;
std::string mode;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<mode<<":"<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr std::uint64_t reports=0x60300000,control=0x60100040;
constexpr std::uint64_t color=std::uint64_t(Memory::rsx_local_base)+0x100,other=std::uint64_t(Memory::rsx_local_base)+0x500,depth=std::uint64_t(Memory::rsx_local_base)+0x300;
void examine(const std::filesystem::path& path,std::string_view kind,bool enable=true){
    mode=std::string(kind)+(enable?"":" predecessor");
    const bool success=enable&&(kind=="valid"||kind=="ids-2-5");
    std::ifstream in(path/(std::string(kind)+".elf"),std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(!proc.enable_rsx_xrgb_sequential_frames());CHECK(proc.enable_rsx_xrgb_headless_readback(255));
    CHECK(proc.enable_gcm_xrgb_wait_flip_enqueue());CHECK(proc.enable_rsx_xrgb_poll_sleep());CHECK(proc.enable_rsx_xrgb_completion_model());CHECK(proc.enable_rsx_xrgb_logical_timestamp_reads());
    if(enable){CHECK(proc.enable_rsx_xrgb_sequential_frames());CHECK(!proc.enable_rsx_xrgb_sequential_frames());}
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    bool seeded=false;unsigned captures=0;Lv2Result r{};
    std::uint64_t first_put=0,first_label=0;
    std::vector<std::uint8_t> first;
    for(unsigned j=0;j<6000;++j){
        if(captures==1 && kind=="stale-slot"){
            if(const auto* imp=proc.imports().at_trap(p.pc);imp&&imp->flip_append()&&proc.flip_append()->commands==1)
                m.write(reports+0x14,4,0x1234);
        }
        r=proc.run(p,m,1);
        if(!seeded&&proc.gcm_first_segment()){
            for(unsigned i=0;i<64;++i){m.write(color+4*i,4,((i*73+17)&255)<<24|0x00112233u);m.write(other+4*i,4,((i*31+19)&255)<<24|0x00445566u);m.write(depth+4*i,4,0x55667788u);}
            seeded=true;
        }
        if(proc.rsx_xrgb_headless_readback()->pending){
            CHECK(proc.latch_rsx_xrgb_readback(m));++captures;first=proc.rsx_xrgb_headless_readback()->rgb_pixels;
            first_put=m.read(control,4);first_label=m.read(reports+0xff0,4);
        }
        if(enable&&proc.rsx_xrgb_sequential_frames()->second.pending){
            CHECK(proc.latch_rsx_xrgb_readback(m));++captures;break;
        }
        if(r.cpu.reason==Stop::timer_wait){
            const auto& f=*proc.rsx_xrgb_headless_readback()->captured;
            CHECK(proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,137)&&proc.advance_to(137)&&proc.deliver_rsx_xrgb_completion(p,m));
            CHECK(proc.advance_to(200));r=proc.run(p,m,0);CHECK(r.cpu.reason==Stop::budget);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    if(!(seeded&&captures==(success?2u:1u)&&proc.rsx_fifo_stats().publishes==captures)){
        std::cerr<<"seed="<<seeded<<" captures="<<captures<<" pubs="<<proc.rsx_fifo_stats().publishes<<" reason="<<name(r.cpu.reason)<<" pc="<<std::hex<<r.cpu.pc<<" detail="<<r.cpu.detail<<" r3="<<p.gpr[3]<<" r4="<<p.gpr[4]<<std::dec<<"\n";
        if(const auto& rej=proc.rsx_state_reject();rej)std::cerr<<"reject io="<<std::hex<<rej->io<<" method="<<rej->method<<" value="<<rej->value<<std::dec<<"\n";
        if(proc.gcm_first_segment())std::cerr<<"current="<<std::hex<<m.read(proc.gcm_first_segment()->context+8,4)<<" put="<<m.read(control,4)<<" get="<<m.read(control+4,4)<<std::dec<<"\n";
    }
    CHECK(seeded&&captures==(success?2u:1u)&&proc.rsx_fifo_stats().publishes==captures);
    CHECK(proc.rsx_xrgb_headless_readback()->rgb_pixels==first&&first.size()==48);
    const auto& f=*proc.rsx_xrgb_headless_readback()->captured;
    CHECK(f.selected.id==(kind=="ids-2-5"?2u:0u)&&f.begin_tick==1&&f.end_tick==3&&f.raw_x_uncalibrated&&f.logical_timing_only);
    CHECK(proc.rsx_xrgb_completion_model()->completed&&proc.flip_waiting()->completed_queries==1&&!proc.flip_waiting()->done);
    for(unsigned i=0;i<64;++i){
        const auto first_word=(((i*73+17)&255)<<24)|((i%16<4)?0x00fe0100u:0x00112233u);
        CHECK(m.read(color+4*i,4)==first_word);
        const auto second_word=(((i*31+19)&255)<<24)|((success&&i%16<4)?0x00fd0200u:0x00445566u);
        CHECK(m.read(other+4*i,4)==second_word);
        CHECK(m.read(depth+4*i,4)==(i%16<4?0xffffff00u:0x55667788u));
    }
    CHECK(m.read(reports+0x1400,8)==(success?4u:1u)&&m.read(reports+0x1410,8)==(success?6u:3u));
    CHECK(m.read(reports+0xff0,4)==(success?first_label+7u:first_label)&&m.read(control+8,4)==UINT32_MAX);
    if(success){
        const auto& model=*proc.rsx_xrgb_sequential_frames();
        CHECK(model.first_history&&model.first_history->reports.ticks[0]==1&&model.first_history->reports.ticks[1]==3&&model.first_history->label.value==first_label);
        CHECK(model.first_history->storage.raw_x_uncalibrated&&model.first_history->storage.committed_clear->rgb==0x00fe0100);
        const auto& second=*model.second.captured;
        CHECK(second.selected.id==(kind=="ids-2-5"?5u:7u)&&second.selected.descriptor.offset==0x500&&second.begin_tick==4&&second.end_tick==6&&second.raw_x_uncalibrated&&second.logical_timing_only);
        CHECK(second.backend_value==first_label+7u&&model.second.rgb_pixels.size()==48&&!model.second.pending&&!proc.latch_rsx_xrgb_readback(m));
        for(unsigned i=0;i<16;++i){CHECK(model.second.rgb_pixels[3*i]==0xfd&&model.second.rgb_pixels[3*i+1]==2&&model.second.rgb_pixels[3*i+2]==0);}
        CHECK(m.read(control,4)==m.read(control+4,4)&&m.read(control,4)>first_put);
    }else{
        CHECK(r.cpu.reason==Stop::model_limit&&m.read(control+4,4)==first_put);
        if(enable)CHECK(!proc.rsx_xrgb_sequential_frames()->first_history&&!proc.rsx_xrgb_sequential_frames()->second.pending&&!proc.rsx_xrgb_sequential_frames()->second.captured);
        CHECK(proc.rsx_xrgb_preserve_storage_model()->committed_clear->rgb==0x00fe0100);
    }
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir(argv[1]);
    for(std::string_view kind:{"valid","ids-2-5","same-id","wrong-desc","overlap","bad-alias","late-nop","missing-tail","stale-slot"})examine(dir,kind);
    examine(dir,"valid",false);
    std::cout<<"Explicit two-frame lifecycle checks="<<checks<<" cases=10; distinct owned display buffers, first capture preserved, second no completion\n";
}
