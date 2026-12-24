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
constexpr std::array<std::string_view,34> modes{"valid1","valid2","valid3","valid4","bad-dma","bad-align","bad-point","bad-size","bad-format","bad-pitch","bad-padding","bad-count","bad-header","instruction-target","outside-program","outside-local","flow","bad-op","bad-src","no-end","overlap","late-tail","no-bind","bad-bind","strict-binding","overlap-surface","late-overlap","overlap-texture","two-programs","prior-commit","draw-tail","truncate","too-many","too-long"};
constexpr std::array<std::uint32_t,4> payload{0x01234567u,0x89abcdefu,0x10203040u,0x50607080u},initial{0xaaaabbbbu,0xccccddddu,0x11112222u,0x33334444u};
constexpr std::uint64_t local=Memory::rsx_local_base,put=Memory::rsx_context_base+0x40;
constexpr auto swap16=[](std::uint32_t w){return (w>>16)|(w<<16);};
void dump(const Memory& m,const std::filesystem::path& out,std::uint32_t base){
    std::ofstream f(out,std::ios::binary);CHECK(f);for(unsigned j=0;j<10;++j){const auto w=m.read(local+base-4+4*j,4);for(int shift=24;shift>=0;shift-=8)f.put(static_cast<char>((w>>shift)&0xffu));}CHECK(f.good());
}
void run(const std::filesystem::path& elf,const std::string& out,bool enabled){
    std::ifstream in(elf,std::ios::binary);CHECK(in);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(in),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());if(mode=="overlap-texture")CHECK(proc.enable_rsx_texture_descriptor_metadata());if(enabled)CHECK(proc.enable_rsx_inline_literal_transfer()&&!proc.enable_rsx_inline_literal_transfer());
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    const bool simple=enabled&&mode.starts_with("valid"),two=enabled&&mode=="two-programs",prior=enabled&&mode=="prior-commit";
    const unsigned n=simple?static_cast<unsigned>(mode.back()-'0'):3u;
    const std::uint32_t base=mode=="strict-binding"?0x140u:0x100u;
    const auto pixels=[&](std::uint32_t at,unsigned written,bool second){
        CHECK(m.data_prefix(local+at-4,40,false)==40&&m.data_prefix(local+at-4,40,true)==40);
        std::array<std::uint32_t,4> inst{0x01001e01,0x1c9dc802,0x0001c800,0x0001c800};
        if(!second){if(mode=="flow")inst[2]|=0x80000000u;if(mode=="bad-op")inst[0]=0x3f001e01;if(mode=="bad-src")inst[1]|=3u;if(mode=="no-end"||mode=="too-long")inst[0]&=~1u;}
        CHECK(m.read(local+at-4,4)==0x10293847&&m.read(local+at+32,4)==(mode=="too-long"?0u:0x10293847u));
        for(unsigned j=0;j<4;++j){CHECK(m.read(local+at+4*j,4)==swap16(inst[j]));CHECK(m.read(local+at+16+4*j,4)==(j<written?payload[j]:initial[j]));}
    };
    bool seen=false;unsigned actual_stores=0;Lv2Result r{};std::uint64_t retired=0;
    for(unsigned j=0;j<10000;++j){
        std::uint32_t op=0;const bool actual=m.fetch32(p.pc,op)&&op==0x92550000u&&p.gpr[21]==put;
        if(actual){++actual_stores;pixels(base,prior&&actual_stores==2?3u:0u,false);if(two)pixels(0x200,0,true);
            if(simple&&mode=="valid3")dump(m,out+"-before-guarded.bin",base);
        }
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(!seen&&proc.rsx_fifo_stats().publishes==1){
            CHECK(simple||two||prior);seen=true;pixels(base,n,false);if(two)pixels(0x200,2,true);
            CHECK(actual&&m.read(put,4)==m.read(put+4,4)&&m.read(put+8,4)==0x11223344);
            const auto& model=*proc.rsx_inline_literal_model();CHECK(model.committed_transfers==(two?2u:1u)&&model.committed_words==(two?5u:n));
            if(simple&&mode=="valid3"){dump(m,out+"-after-guarded.bin",base);std::cout<<"owned actual CPU PUT committed literal3 raw words, fourth lane untouched, instruction+guards exact, retired="<<retired<<" imports="<<proc.import_calls()<<" GET="<<std::hex<<m.read(put+4,4)<<std::dec<<" no shader execution\n";}
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(actual_stores==(prior?2u:1u)&&seen==(simple||two||prior));CHECK(!proc.headless_flip());
    if(simple||two)CHECK(r.cpu.reason==Stop::guest_exit&&r.exit_status==0&&proc.rsx_fifo_stats().publishes==1&&!proc.rsx_state_reject());
    else{
        CHECK(r.cpu.reason==Stop::model_limit&&proc.rsx_state_reject());pixels(base,prior?3u:0u,false);
        CHECK(proc.rsx_fifo_stats().publishes==(prior?1u:0u)&&m.read(put,4)>m.read(put+4,4));
        CHECK(m.read(put+8,4)==(prior?0x11223344u:UINT32_MAX));
        const auto& reject=*proc.rsx_state_reject();
        const bool stage=enabled&&(mode=="late-tail"||mode=="strict-binding"||mode=="late-overlap"||mode=="prior-commit"||mode=="draw-tail");
        CHECK(reject.staged_inline_literal_transfers==(stage?1u:0u)&&reject.staged_inline_literal_words==(stage?(prior?4u:3u):0u));
        if(stage){const auto& w=reject.staged_inline_literals[0];CHECK(w.program_offset==base&&w.program_bytes==32&&w.destination==base+16&&w.word_count==(prior?4u:3u));if(!prior)for(unsigned j=0;j<3;++j)CHECK(w.data[j]==payload[j]);}
        if(enabled){const auto& model=*proc.rsx_inline_literal_model();CHECK(model.committed_transfers==(prior?1u:0u)&&model.committed_words==(prior?3u:0u));}
        else CHECK(!proc.rsx_inline_literal_model()&&reject.method==0x6188&&reject.value==0xfeed0000);
    }
    std::cout<<"owned inline mode="<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" stop="<<name(r.cpu.reason)<<" committed transfers="<<(proc.rsx_inline_literal_model()?proc.rsx_inline_literal_model()->committed_transfers:0u)<<"\n";
}
int main(int argc,char** argv){
    CHECK(argc==3);const std::filesystem::path dir=argv[1];const std::string out=argv[2];
    {Lv2Process p;CHECK(!p.enable_rsx_inline_literal_transfer());CHECK(p.enable_rsx_xrgb_clear_probe());CHECK(!p.enable_rsx_inline_literal_transfer());}
    {Lv2Process p;CHECK(p.enable_rsx_point_bridge());CHECK(!p.enable_rsx_inline_literal_transfer());}
    for(const auto m:modes){mode=m;run(dir/(std::string(m)+".elf"),out,true);}mode="strict-disabled";run(dir/"valid3.elf",out,false);
    std::cout<<"Inline literal transfer checks="<<checks<<" cases=35; actual owned guest raw literal storage only, no shader execution\n";
}
