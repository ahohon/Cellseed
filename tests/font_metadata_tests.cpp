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
unsigned checks=0,calls=0;
std::string_view mode;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<mode<<":"<<__LINE__<<": " #x "\n";std::abort();}}while(false)
bool refuse(const RsxIndexedDraw&,std::span<std::uint8_t>,std::span<std::uint8_t>,RsxIndexedRenderOutcome&) noexcept {++calls;return false;}
constexpr std::uint64_t put=Memory::rsx_context_base+0x40;
struct Span {std::uint64_t base,size;};
constexpr std::array<Span,11> spans{{{0xf57afc0,1280*720*4},{0xee72f40,1280*720*4},{0xee72c80,640},{0xee62c00,65536},
 {0xee49300,50784},{0xee46280,12288},{0xee62b80,80},{0xee5eb00,16384},{0xee5ba80,192},{0xee59a00,128},{0xee55980,256}}};
void run(const std::filesystem::path& path){
    std::ifstream f(path,std::ios::binary);CHECK(f);std::vector<std::uint8_t>b{std::istreambuf_iterator<char>(f),{}};
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_rsx_shade_model_metadata());CHECK(proc.enable_rsx_front_face_metadata());CHECK(proc.enable_rsx_xrgb_descriptor_metadata());CHECK(proc.enable_rsx_texture_cache_metadata());CHECK(proc.enable_rsx_texture_descriptor_metadata());CHECK(proc.enable_generic_xrgb_preserve_clear());CHECK(proc.enable_rsx_depth_control_metadata());CHECK(proc.enable_rsx_viewport_clip_metadata());CHECK(proc.enable_rsx_inline_literal_transfer());CHECK(proc.enable_rsx_fragment_bind64_metadata());CHECK(proc.enable_rsx_indexed_metadata());CHECK(proc.enable_rsx_indexed_renderer(refuse,2));CHECK(proc.enable_rsx_font_metadata());CHECK(!proc.enable_rsx_font_metadata());CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    std::array<std::vector<std::uint64_t>,spans.size()> before;
    bool saw=false;Lv2Result r{};std::uint64_t retired=0;calls=0;
    for(unsigned i=0;i<2000000;++i){std::uint32_t op=0;const bool actual=m.fetch32(p.pc,op)&&op==0x92550000u&&p.gpr[21]==put;
        if(actual){CHECK(!saw);saw=true;for(unsigned z=0;z<spans.size();++z){const auto at=Memory::rsx_local_base+spans[z].base-16u,n=spans[z].size+32u;CHECK(m.data_prefix(at,n,false)==n);before[z].reserve(n/8);for(std::uint64_t off=0;off<n;off+=8)before[z].push_back(m.read(at+off,8));}}
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(actual){CHECK(r.cpu.reason==Stop::model_limit&&calls==0&&proc.rsx_fifo_stats().publishes==0&&proc.rsx_indexed_bridge_stats()->committed_draws==0&&proc.rsx_inline_literal_model()->committed_transfers==0&&m.read(put,4)>m.read(put+4,4));
            for(unsigned z=0;z<spans.size();++z)for(std::size_t k=0;k<before[z].size();++k)CHECK(m.read(Memory::rsx_local_base+spans[z].base-16u+8*k,8)==before[z][k]);
            const auto& rej=proc.rsx_state_reject();CHECK(rej&&rej->staged_font_metadata);
            const auto& font=*rej->staged_font_metadata;
            if(mode=="valid"){CHECK(rej->method==0x1808&&rej->value==8&&font.vertices==16&&font.quads==4&&font.validated_stage==4);CHECK(font.blend_src==0x03020302u&&font.blend_dst==0x03030303u&&font.blend_equation==0x80068006u&&font.blend==1u&&font.logic==0u&&font.depth==0u);}
            else {CHECK(!font.vertices&&!font.quads&&font.validated_stage<4);
                const auto expected=mode=="bad-blend"?0x314u:mode=="bad-equation"?0x320u:mode=="bad-logic"?0x374u:mode=="bad-depth"?0xa74u:mode=="bad-format"?0x1a00u:mode=="bad-pitch"?0x1740u:mode=="bad-fp-control"?0x1d60u:0x1808u;
                CHECK(rej->method==expected);}

            std::cout<<"font metadata "<<mode<<" actual PUT retired="<<retired<<" refusal="<<std::hex<<rej->method<<":"<<rej->value<<std::dec<<" vertices="<<font.vertices<<" quads="<<font.quads<<" callbacks="<<calls<<" commit="<<proc.rsx_fifo_stats().publishes<<"\n";
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(saw&&r.cpu.reason==Stop::model_limit);
}
int main(int argc,char** argv){CHECK(argc==2);for(auto m:{"valid","bad-blend","bad-equation","bad-logic","bad-depth","bad-format","bad-pitch","bad-fp-control","bad-color","bad-count","alias-vertex","two-only"}){mode=m;run(std::filesystem::path(argv[1])/(std::string(mode)+".elf"));}std::cout<<"font metadata checks="<<checks<<" cases=12; no draw execution\n";}
