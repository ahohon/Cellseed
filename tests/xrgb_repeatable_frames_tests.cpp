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
void examine(const std::filesystem::path& path,std::string_view kind,bool enable=true,unsigned explicit_limit=0){
    mode=std::string(kind)+(enable?"":" predecessor")+(explicit_limit?" limit="+std::to_string(explicit_limit):"");
    const unsigned limit=explicit_limit?explicit_limit:(kind=="three"?3u:4u),expected=enable?(kind=="four"||kind=="three"?limit:2u):1u;
    std::ifstream in(path/(std::string(kind)+".elf"),std::ios::binary);CHECK(in);std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(!proc.enable_rsx_xrgb_repeatable_frames(limit));CHECK(proc.enable_rsx_xrgb_headless_readback(255));
    CHECK(proc.enable_gcm_xrgb_wait_flip_enqueue());CHECK(proc.enable_rsx_xrgb_poll_sleep());CHECK(proc.enable_rsx_xrgb_completion_model());CHECK(proc.enable_rsx_xrgb_logical_timestamp_reads());
    CHECK(!proc.enable_rsx_xrgb_repeatable_frames(0)&&!proc.enable_rsx_xrgb_repeatable_frames(5));
    if(enable){CHECK(proc.enable_rsx_xrgb_repeatable_frames(limit));CHECK(!proc.enable_rsx_xrgb_repeatable_frames(limit)&&!proc.enable_rsx_xrgb_sequential_frames());}
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    bool seeded=false;unsigned captures=0;Lv2Result r{};
    std::array<std::uint64_t,4> puts{},labels{};
    std::array<std::vector<std::uint8_t>,4> archive;
    for(unsigned j=0;j<60000;++j){
        if(captures==2 && kind=="stale-slot"){
            if(const auto* imp=proc.imports().at_trap(p.pc);imp&&imp->flip_append()&&proc.flip_append()->commands==2)m.write(reports+0x14,4,0x1234);
        }
        r=proc.run(p,m,1);
        if(!seeded&&proc.gcm_first_segment()){
            for(unsigned i=0;i<64;++i){m.write(color+4*i,4,((i*73+17)&255)<<24|0x00112233u);m.write(other+4*i,4,((i*31+19)&255)<<24|0x00445566u);m.write(depth+4*i,4,0x55667788u);}
            seeded=true;
        }
        const auto* active=proc.current_xrgb_readback();
        if(active&&active->pending){
            CHECK(proc.latch_rsx_xrgb_readback(m));++captures;
            archive[captures-1]=active->rgb_pixels;puts[captures-1]=m.read(control,4);labels[captures-1]=m.read(reports+0xff0,4);
            CHECK(active->captured->begin_tick==captures*3-2&&active->captured->end_tick==captures*3&&active->captured->selected.id==(captures%2?2u:5u));
            const auto offset=captures%2?color:other;
            for(unsigned i=0;i<64;++i){
                const auto x=captures%2?((i*73+17)&255):((i*31+19)&255);
                const auto shade=(255-captures)<<16|captures<<8;
                CHECK(m.read(offset+4*i,4)==(x<<24|((i%16<4)?shade:(captures%2?0x00112233u:0x00445566u))));
            }
            if(captures>1){
                const auto& history=proc.rsx_xrgb_repeatable_frames()->completed_epochs[captures-2];
                CHECK(history&&history->prior.reports.committed_events==3*(captures-1)&&history->prior.label.value==labels[captures-2]&&history->timestamp_reads.counts[0]==1&&history->timestamp_reads.counts[1]==1);
                CHECK(history->completion.guest_put==puts[captures-2]&&history->sleep.completed==1);
            }
        }
        if(r.cpu.reason==Stop::timer_wait){
            const auto& f=*active->captured;
            const auto clock=proc.clock_us(),due=clock+70+captures,deadline=clock+200;
            CHECK(proc.wake_us()==deadline&&proc.flip_waiting()->waiting_queries==captures);
            if(captures>1){const auto& stale=*proc.rsx_xrgb_repeatable_frames()->completed_epochs[captures-2];CHECK(!proc.schedule_rsx_xrgb_completion(p,m,stale.completion.buffer_id,stale.completion.flip_io,due));}
            CHECK(proc.schedule_rsx_xrgb_completion(p,m,f.selected.id,f.flip_io,due)&&!proc.advance_to(deadline));
            CHECK(proc.advance_to(due)&&proc.deliver_rsx_xrgb_completion(p,m)&&!proc.deliver_rsx_xrgb_completion(p,m));
            CHECK(proc.advance_to(deadline));r=proc.run(p,m,0);CHECK(r.cpu.reason==Stop::budget);
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    if(!seeded||captures!=expected||r.cpu.reason!=Stop::model_limit)
       std::cerr<<"seed="<<seeded<<" captures="<<captures<<" expected="<<expected<<" reason="<<name(r.cpu.reason)<<" pc="<<std::hex<<r.cpu.pc<<" detail="<<r.cpu.detail<<std::dec<<" pubs="<<proc.rsx_fifo_stats().publishes<<"\\n";
    CHECK(seeded&&captures==expected&&proc.rsx_fifo_stats().publishes==captures&&r.cpu.reason==Stop::model_limit);
    CHECK(m.read(control+4,4)==puts[captures-1]&&m.read(reports+0xff0,4)==labels[captures-1]&&m.read(reports+0x1400,8)==captures*3-2&&m.read(reports+0x1410,8)==captures*3);
    CHECK(proc.flip_waiting()->completed_queries==captures&&proc.flip_waiting()->resets==captures+1&&!proc.flip_waiting()->done&&proc.clock_us()==200*captures);
    // Reused buffers are live only according to the last accepted epoch;
    // a refused subsequent publication cannot change either attachment.
    for(unsigned i=0;i<64;++i){
        const unsigned last_first=(captures+1u)/2u*2u-1u,last_second=captures/2u*2u;
        const auto red1=((255-last_first)<<16)|(last_first<<8);
        const auto red2=last_second?((255-last_second)<<16)|(last_second<<8):0x00445566u;
        CHECK(m.read(color+4*i,4)==((((i*73+17)&255)<<24)|((i%16<4)?red1:0x00112233u)));
        CHECK(m.read(other+4*i,4)==((((i*31+19)&255)<<24)|((i%16<4)?red2:0x00445566u)));
        CHECK(m.read(depth+4*i,4)==(i%16<4?0xffffff00u:0x55667788u));
    }

    for(unsigned k=1;k<=captures;++k){
        const auto& h=k==1?*proc.rsx_xrgb_headless_readback():proc.rsx_xrgb_repeatable_frames()->additional[k-2];
        CHECK(h.captured&&h.rgb_pixels==archive[k-1]&&h.captured->raw_x_uncalibrated&&h.captured->logical_timing_only);
        for(unsigned i=0;i<16;++i)CHECK(h.rgb_pixels[3*i]==255-k&&h.rgb_pixels[3*i+1]==k&&h.rgb_pixels[3*i+2]==0);
    }
    if(enable&&captures<4){CHECK(!proc.rsx_xrgb_repeatable_frames()->completed_epochs[captures-1]);}
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir(argv[1]);
    for(std::string_view kind:{"four","three","bad-tail","stale-slot","bad-id","rebind"})examine(dir,kind);
    examine(dir,"three",false);
    examine(dir,"three",true,2);
    std::cout<<"Explicit repeatable XRGB epoch checks="<<checks<<" cases=8; 2/3/4 finite caps, alternating registered buffers and immutable archive, no physical cadence\\n";
}
