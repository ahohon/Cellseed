#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
unsigned checks=0;
std::string_view mode;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<mode<<":"<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr std::array<std::string_view,24> modes{"valid","clip-all","cache-ni","draw-valid","draw-split","draw-three","bad-clip","bad-high-clip","bad-cache","bad-ni","bad-index-dma","bad-index-align","bad-index-range","duplicate-index","bad-mask","no-attribute","bad-index","bad-range-start","bad-count","bad-end","truncated","bad-topology","late-tail","prior-commit"};
constexpr auto at=Memory::rsx_local_base+0x2fc,put=Memory::rsx_context_base+0x40;
void run(const std::filesystem::path& elf,bool enable){
    std::ifstream in(elf,std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_rsx_inline_literal_transfer());CHECK(proc.enable_rsx_fragment_bind64_metadata());if(enable)CHECK(proc.enable_rsx_indexed_metadata()&&!proc.enable_rsx_indexed_metadata());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const bool simple=enable&&(mode=="valid"||mode=="clip-all"||mode=="cache-ni"),draw=enable&&(mode=="draw-valid"||mode=="draw-split"||mode=="draw-three");
    const bool prior=enable&&mode=="prior-commit";unsigned stores=0;Lv2Result r{};std::uint64_t retired=0;std::array<std::uint32_t,4> before{};std::array<std::uint32_t,9> vertices{};
    for(unsigned j=0;j<10000;++j){std::uint32_t op=0;const bool actual=m.fetch32(p.pc,op)&&op==0x92550000u&&p.gpr[21]==put;
        if(actual){CHECK(m.data_prefix(at,16,false)==16);CHECK(m.data_prefix(Memory::rsx_local_base+0x400,36,false)==36);++stores;if(stores==1){for(unsigned i=0;i<4;++i)before[i]=static_cast<std::uint32_t>(m.read(at+4*i,4));for(unsigned i=0;i<9;++i)vertices[i]=static_cast<std::uint32_t>(m.read(Memory::rsx_local_base+0x400+4*i,4));}else CHECK(prior&&stores==2&&proc.rsx_fifo_stats().publishes==1);}
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(actual){for(unsigned i=0;i<4;++i)CHECK(m.read(at+4*i,4)==before[i]);for(unsigned i=0;i<9;++i)CHECK(m.read(Memory::rsx_local_base+0x400+4*i,4)==vertices[i]);if(simple||(prior&&stores==1))CHECK(m.read(put,4)==m.read(put+4,4)&&m.read(put+8,4)==0x11223344);}
        if(r.cpu.reason!=Stop::budget)break;}
    CHECK(stores==(prior?2u:1u));CHECK(!proc.headless_flip());
    if(simple){CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&proc.rsx_fifo_stats().publishes==1&&!proc.rsx_state_reject());const auto& x=*proc.rsx_indexed_metadata();CHECK(x.clip_planes==(mode=="clip-all"?0x210210u:0u)&&x.cache_generation==(mode=="cache-ni"?3u:1u)&&x.index_offset==0x300&&x.index_dma==0x10&&x.packets==3&&x.writes==(mode=="cache-ni"?6u:4u)&&!x.candidate_count);}
    else{CHECK(r.cpu.reason==Stop::model_limit&&proc.rsx_state_reject()&&proc.rsx_fifo_stats().publishes==(prior?1u:0u)&&m.read(put,4)>m.read(put+4,4)&&m.read(put+8,4)==(prior?0x11223344u:UINT32_MAX));
        if(enable){const auto& x=*proc.rsx_indexed_metadata();if(prior)CHECK(x.clip_planes==0&&x.cache_generation==1&&x.index_offset==0x300&&x.index_dma==0x10&&x.packets==3&&x.writes==4&&!x.candidate_count);else CHECK(!x.clip_planes&&!x.cache_generation&&!x.index_offset&&!x.index_dma&&!x.packets&&!x.writes&&!x.candidate_count);}
        else CHECK(!proc.rsx_indexed_metadata()&&proc.rsx_state_reject()->method==0x1478);
        if(draw){const auto& rej=*proc.rsx_state_reject();CHECK(rej.method==0x1808&&rej.value==5&&rej.staged_indexed_metadata);const auto& x=*rej.staged_indexed_metadata;CHECK(x.clip_planes==0&&x.cache_generation==1&&x.index_offset==0x300&&x.index_dma==0x10&&x.candidate_count==3&&x.candidate_min==0&&x.candidate_max==2&&x.candidate_ranges==(mode=="draw-three"?3u:mode=="draw-split"?2u:1u)&&x.attribute_mask==1);}
        if(mode=="bad-index"||mode=="bad-mask"||mode=="no-attribute"||mode=="bad-range-start"||mode=="bad-count"||mode=="bad-end"||mode=="truncated"||mode=="bad-topology")CHECK(proc.rsx_state_reject()->method==0x181c);
    }
    std::cout<<"owned indexed metadata mode="<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" stop="<<name(r.cpu.reason)<<" committed="<<proc.rsx_fifo_stats().publishes<<"\n";
}
int main(int argc,char** argv){CHECK(argc==2);const std::filesystem::path dir=argv[1];{Lv2Process p;CHECK(!p.enable_rsx_indexed_metadata());CHECK(p.enable_rsx_clear_state());CHECK(p.enable_rsx_inline_literal_transfer());CHECK(p.enable_rsx_fragment_bind64_metadata());CHECK(p.enable_rsx_indexed_metadata());}for(auto m:modes){mode=m;run(dir/(std::string(m)+".elf"),true);}mode="strict-disabled";run(dir/"valid.elf",false);std::cout<<"indexed metadata checks="<<checks<<" cases=25; no draw execution\n";}
