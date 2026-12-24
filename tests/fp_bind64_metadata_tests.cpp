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
constexpr std::array<std::string_view,36> modes{"valid","zero-coords","centroid","max-temps","bad-dma","bad-alignment","bad-high","flow","bad-op","bad-src","half-dst","half-temp","precision","bad-nodst","reserved-input","no-end","missing-coord","duplicate-coord","unused-coord","bad-coord","bad-count","bad-control","few-temps","many-temps","missing-control","coord-before","control-before","second-bind","late-tail","draw-tail","overlap-surface","late-overlap","prior-commit","transfer-valid","transfer-late-tail","transfer-bad-control"};
constexpr std::uint64_t at=Memory::rsx_local_base+0x140,put=Memory::rsx_context_base+0x40;
constexpr std::array<std::uint32_t,3> payload{0x01234567u,0x89abcdefu,0x10203040u};
void run(const std::filesystem::path& elf,bool enable){
    std::ifstream in(elf,std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_rsx_inline_literal_transfer());if(enable)CHECK(proc.enable_rsx_fragment_bind64_metadata()&&!proc.enable_rsx_fragment_bind64_metadata());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const bool simple=enable&&(mode=="valid"||mode=="zero-coords"||mode=="centroid"||mode=="max-temps"||mode=="transfer-valid"),prior=enable&&mode=="prior-commit",transfer=mode=="transfer-valid"||prior;
    std::array<std::uint32_t,14> before{};bool saw=false;unsigned stores=0;Lv2Result r{};std::uint64_t retired=0;
    const auto assert_pixels=[&](bool changed){
        for(unsigned j=0;j<before.size();++j)CHECK(m.read(at-4+4*j,4)==(changed&&j>=9&&j<12?payload[j-9]:before[j]));
    };
    const auto assert_metadata=[&](){
        const auto& f=*proc.rsx_fragment_binding();const bool zero=mode=="zero-coords"||mode=="max-temps";
        CHECK(f.address==0x141&&f.local_offset==0x140&&f.metadata_complete&&f.program_bytes==48);
        const auto n=mode=="max-temps"?64u:4u;
        CHECK(f.required_temporaries==n&&f.declared_temporaries==n&&f.control==(n<<24|0x440u));
        CHECK(f.required_texcoords==(zero?0u:4u));
        for(unsigned i=0;i<8;i++){if(!zero&&i==2)CHECK(f.texcoord_controls[i]==(mode=="centroid"?0x11u:1u));else CHECK(!f.texcoord_controls[i]);}
        CHECK(f.packets==(zero?2u:3u)&&f.writes==f.packets);
    };
    for(unsigned j=0;j<10000;++j){
        std::uint32_t op=0;const bool actual=m.fetch32(p.pc,op)&&op==0x92550000u&&p.gpr[21]==put;
        if(actual){++stores;CHECK(m.data_prefix(at-4,56,false)==56&&m.data_prefix(at-4,56,true)==56);if(stores==1){for(unsigned k=0;k<before.size();++k)before[k]=static_cast<std::uint32_t>(m.read(at-4+4*k,4));CHECK(before[0]==0x10293847);}
            else {CHECK(prior&&saw);assert_pixels(true);assert_metadata();}}
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(!saw&&proc.rsx_fifo_stats().publishes==1){CHECK(simple||prior);saw=true;assert_pixels(transfer);assert_metadata();CHECK(actual&&m.read(put,4)==m.read(put+4,4)&&m.read(put+8,4)==0x11223344);const auto& model=*proc.rsx_inline_literal_model();CHECK(model.committed_transfers==(transfer?1u:0u)&&model.committed_words==(transfer?3u:0u));}
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(stores==(prior?2u:1u)&&saw==(simple||prior));CHECK(!proc.headless_flip());
    if(simple){CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&proc.rsx_fifo_stats().publishes==1&&!proc.rsx_state_reject());assert_metadata();}
    else{CHECK(r.cpu.reason==Stop::model_limit&&proc.rsx_state_reject());assert_pixels(prior);CHECK(proc.rsx_fifo_stats().publishes==(prior?1u:0u)&&m.read(put,4)>m.read(put+4,4));
        CHECK(m.read(put+8,4)==(prior?0x11223344u:UINT32_MAX));if(prior)assert_metadata();else{const auto& f=*proc.rsx_fragment_binding();CHECK(!f.address&&!f.local_offset&&!f.control&&!f.metadata_complete&&!f.program_bytes&&!f.required_temporaries&&!f.declared_temporaries&&!f.required_texcoords&&!f.packets&&!f.writes);for(auto t:f.texcoord_controls)CHECK(!t);}
        const auto& model=*proc.rsx_inline_literal_model();CHECK(model.committed_transfers==(prior?1u:0u)&&model.committed_words==(prior?3u:0u));
        if(!enable){CHECK(proc.rsx_state_reject()->method==0x8e4&&proc.rsx_state_reject()->value==0x141&&!proc.rsx_state_reject()->staged_fragment_metadata);}
        if(mode=="late-tail"||mode=="transfer-late-tail"||mode=="draw-tail"||mode=="late-overlap")CHECK(proc.rsx_state_reject()->staged_fragment_metadata&&proc.rsx_state_reject()->staged_fragment_metadata->metadata_complete);
    }
    std::cout<<"owned FP bind64 mode="<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" stop="<<name(r.cpu.reason)<<" committed="<<proc.rsx_fifo_stats().publishes<<"\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::filesystem::path dir=argv[1];
    {Lv2Process p;CHECK(!p.enable_rsx_fragment_bind64_metadata());CHECK(p.enable_rsx_clear_state());CHECK(!p.enable_rsx_fragment_bind64_metadata());CHECK(p.enable_rsx_inline_literal_transfer());CHECK(p.enable_rsx_fragment_bind64_metadata());CHECK(!p.enable_rsx_fragment_bind64_metadata());}
    for(const auto m:modes){mode=m;run(dir/(std::string(m)+".elf"),true);}mode="strict-disabled";run(dir/"valid.elf",false);
    std::cout<<"FP bind64 metadata checks="<<checks<<" cases=37; no shader execution\n";
}
