#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "indexed_draw_snapshot.hpp"
#include "font_draw.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
namespace ideal=cellseed::rsx_ideal_draw;
unsigned checks=0,calls=0,font_calls=0;
std::vector<cellseed::rsx_ideal_font::Probe> probes;
std::vector<std::uint8_t> sphere_fp,torus_fp;
std::string_view mode;
bool ref_profile(){return mode.starts_with("reference-");}
bool successful(){return mode=="valid"||mode=="reference-three";}

#define CHECK(x) do{++checks;if(!(x)){std::cerr<<mode<<":"<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr unsigned W=1280,H=720,P=5120;
constexpr std::uint64_t cb=Memory::rsx_local_base+0xf57afc0ull,db=Memory::rsx_local_base+0xee72f40ull,fpbase=Memory::rsx_local_base+0xee72c80ull,put=Memory::rsx_context_base+0x40;
std::vector<std::uint8_t> read(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);CHECK(f);return {std::istreambuf_iterator<char>(f),{}};}
void write(const std::filesystem::path& path,std::span<const std::uint8_t> a){std::ofstream f(path,std::ios::binary);CHECK(f);f.write(reinterpret_cast<const char*>(a.data()),static_cast<std::streamsize>(a.size()));CHECK(f);}
std::uint32_t be(std::span<const std::uint8_t> a,std::size_t n){return std::uint32_t(a[n])<<24|std::uint32_t(a[n+1])<<16|std::uint32_t(a[n+2])<<8|a[n+3];}
bool renderer(const RsxIndexedDraw& in,std::span<std::uint8_t> c,std::span<std::uint8_t> z,RsxIndexedRenderOutcome& out) noexcept {
    ++calls;
    if(ref_profile()){CHECK(in.indexed.reference_init);const auto& q=*in.indexed.reference_init;
        CHECK(q.raw[6]==1u&&q.raw[1]==0u&&q.raw[3]==0u&&q.uncalibrated_reference_init&&q.uncalibrated_dither_quantization);
        for(auto origin:q.origin)CHECK(origin==RsxToggleOrigin::reference_init);}
    const auto& expected_program=calls==1?sphere_fp:torus_fp;
    if(in.fragment_program.size()!=expected_program.size()||!std::equal(in.fragment_program.begin(),in.fragment_program.end(),expected_program.begin()))return false;
    ideal::Draw d{};d.model=ideal::Model::separate_rne_ieee_tiny;d.vertex_count=in.vertex_count;
    d.position={in.attributes[0],in.arrays.attributes[0].stride,3};d.normal={in.attributes[2],in.arrays.attributes[2].stride,3};d.uv={in.attributes[8],in.arrays.attributes[8].stride,2};
    d.indices_be_u16=in.indices;d.vertex_program=in.vertex_program;d.fragment_program=in.fragment_program;d.texture_argb8=in.texture_bytes;
    for(unsigned i=0;i<d.constants.size();++i)if(in.parameters.constants[i]){d.constants[i].defined=15;d.constants[i].bits=*in.parameters.constants[i];}
    d.viewport={0,0,in.surface.width,in.surface.height};d.scissor={in.clear.scissor_h&0xffffu,in.clear.scissor_v&0xffffu,in.clear.scissor_h>>16,in.clear.scissor_v>>16};
    d.texture_width=in.texture.width;d.texture_height=in.texture.height;d.texture_pitch=in.texture.pitch;
    ideal::StateWords s{};s.attachment=ideal::AttachmentFormat::linear_xrgb8_z24s8;
    using T=ideal::Toggle;const auto t=[](std::optional<std::uint32_t> v){return !v?T::unknown:*v?T::on:T::off;};
    s.cull=t(in.indexed.disable_toggles[0]);s.blend=t(in.indexed.disable_toggles[1]);s.alpha_test=t(in.indexed.disable_toggles[2]);s.logic=t(in.indexed.disable_toggles[3]);
    s.stencil_test=in.indexed.disable_toggles[4]==0&&in.indexed.disable_toggles[5]==0?T::off:T::unknown;s.depth_test=t(in.raster.depth_test);s.depth_write=t(in.clear.depth_mask);
    s.color_mask=in.raster.color_mask;s.shade=in.raster.shade_model;s.depth_func=in.raster.depth_func;s.front_face=in.raster.front_face;s.depth_control=in.raster.z_min_max_control;s.user_clip=in.indexed.clip_planes;s.index_format=in.indexed.index_dma;
    s.texture_format=in.texture.format;s.texture_remap=in.texture.remap;s.texture_control=in.texture.control;s.texture_filter=in.texture.filter;s.texture_wrap=in.texture.wrap;
    auto owned=ideal::OwnedDrawSnapshot::capture(d,s);if(!owned){std::cerr<<"snapshot refused\n";return false;}
    const auto r=owned->evaluate({c,z,in.surface.width,in.surface.height,*in.surface.pitch[0],*in.surface.pitch[4]});
    std::cout<<"actual callback result="<<r.success<<" reason="<<r.reason<<" triangles="<<r.triangles<<" depth_pass="<<r.depth_passes<<" actual_FP="<<r.fp_calls<<" uncalibrated="<<r.uncalibrated<<"\n";
    if(!r.success)return false;
    out={r.triangles,r.depth_passes,r.fp_calls,r.uncalibrated};
    if(mode=="indexed-refuse"&&calls==2)return false;
    return true;
}
bool font_renderer(const RsxFontDraw& in,std::span<std::uint8_t> c,std::span<std::uint8_t> z,RsxFontRenderOutcome& out) noexcept {
    ++font_calls;
    CHECK(in.raster.depth_test==0u&&in.font.depth==0u&&in.font.blend==1u&&in.font.logic==0u);
    namespace f=cellseed::rsx_ideal_font;
    const f::Draw draw{f::Model::ideal_rne_zero_temps_linear_magnify_binary_alpha,in.font.vertices,in.vertex_program,in.fragment_program,
        in.position,in.color,in.uv,in.atlas,{0,0,in.surface.width,in.surface.height},
        {in.clear.scissor_h&0xffffu,in.clear.scissor_v&0xffffu,in.clear.scissor_h>>16,in.clear.scissor_v>>16}};
    auto r=f::render(draw,{c,z,in.surface.width,in.surface.height,*in.surface.pitch[0],*in.surface.pitch[4]});
    std::cout<<"font callback result="<<r.success<<" reason="<<r.reason<<" covered="<<r.covered<<" changed="<<r.changed<<" uncalibrated="<<r.uncalibrated<<"\n";
    if(!r.success)return false;
    out={r.quads,r.covered,r.transparent,r.foreground,r.changed,r.uncalibrated};
    probes=std::move(r.probes);
    if(mode=="font-refuse"||mode=="reference-font-refuse")return false; // after all 3 scopes performed actual private work
    if(mode=="depth-corrupt")z[0]^=1;
    if(mode=="x-corrupt")c[0]^=1;
    return true;
}
void run(const std::filesystem::path& fixture,const std::filesystem::path& outdir,std::span<const std::uint8_t> own,std::span<const std::uint8_t> expected,std::span<const std::uint8_t> ez){
    auto b=read(fixture);Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_rsx_shade_model_metadata());CHECK(proc.enable_rsx_front_face_metadata());CHECK(proc.enable_rsx_xrgb_descriptor_metadata());CHECK(proc.enable_rsx_texture_cache_metadata());CHECK(proc.enable_rsx_texture_descriptor_metadata());CHECK(proc.enable_generic_xrgb_preserve_clear());CHECK(proc.enable_rsx_depth_control_metadata());CHECK(proc.enable_rsx_viewport_clip_metadata());CHECK(proc.enable_rsx_inline_literal_transfer());CHECK(proc.enable_rsx_fragment_bind64_metadata());CHECK(proc.enable_rsx_indexed_metadata());CHECK(proc.enable_rsx_indexed_renderer(renderer,2));CHECK(proc.enable_rsx_font_metadata());CHECK(proc.enable_rsx_font_renderer(font_renderer));CHECK(!proc.enable_rsx_font_renderer(font_renderer));if(ref_profile())CHECK(proc.enable_rsx_reference_init_ideal_rne());CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    static constexpr unsigned n=static_cast<unsigned>(W*H*4);std::vector<std::uint8_t> oldc(n+32),oldz(n+32),oldfp(672),color(n+32),depth(n+32),program(672);bool saw=false;std::optional<std::uint32_t> old_depth;std::array<std::optional<std::uint32_t>,6> old_toggles{};std::optional<RsxReferenceInit> old_ref;std::uint64_t get_before=0,ref_before=0;Lv2Result r{};std::uint64_t retired=0;calls=0;font_calls=0;probes.clear();
    const auto snapshot=[&](auto base,std::vector<std::uint8_t>& out){CHECK(m.data_prefix(base,out.size(),false)==out.size());for(std::size_t i=0;i<out.size();++i)out[i]=static_cast<std::uint8_t>(m.read(base+i,1));};
    for(unsigned i=0;i<2000000;++i){std::uint32_t op=0;const bool actual=m.fetch32(p.pc,op)&&op==0x92550000u&&p.gpr[21]==put;
        if(actual){CHECK(!saw);saw=true;if(ref_profile()){old_ref=proc.rsx_indexed_metadata()->reference_init;CHECK(old_ref&&old_ref->raw[6]==1u&&!old_ref->uncalibrated_reference_init&&!old_ref->uncalibrated_dither_quantization);for(auto origin:old_ref->origin)CHECK(origin==RsxToggleOrigin::reference_init);}
            old_depth=proc.rsx_raster_state()->depth_test;old_toggles=proc.rsx_indexed_metadata()->disable_toggles;get_before=m.read(put+4,4);ref_before=m.read(put+8,4);snapshot(cb-16,oldc);snapshot(db-16,oldz);snapshot(fpbase-16,oldfp);}
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(actual){snapshot(cb-16,color);snapshot(db-16,depth);snapshot(fpbase-16,program);
            if(successful()){
                if(proc.rsx_state_reject())std::cerr<<"unexpected reject IO="<<std::hex<<proc.rsx_state_reject()->io<<" method="<<proc.rsx_state_reject()->method<<" value="<<proc.rsx_state_reject()->value<<std::dec<<"\n";
                CHECK(proc.rsx_fifo_stats().publishes==1&&proc.rsx_indexed_bridge_stats()->committed_draws==2&&proc.rsx_indexed_bridge_stats()->uncalibrated&&proc.rsx_inline_literal_model()->committed_transfers==14&&proc.rsx_inline_literal_model()->committed_words==38&&calls==2&&font_calls==1);
                if(ref_profile()){const auto& q=*proc.rsx_indexed_metadata()->reference_init;CHECK(q.context_id==old_ref->context_id&&q.raw[6]==1u&&q.raw[1]==1u&&q.raw[3]==0u&&q.uncalibrated_reference_init&&q.uncalibrated_dither_quantization);for(unsigned slot=0;slot<8;++slot)CHECK(q.origin[slot]==(slot==1u||slot==3u?RsxToggleOrigin::guest_packet:RsxToggleOrigin::reference_init));}
                CHECK(proc.rsx_raster_state()->depth_test==0u&&proc.rsx_indexed_metadata()->disable_toggles[1]==1u&&proc.rsx_indexed_metadata()->disable_toggles[3]==0u);
                const auto& fs=*proc.rsx_font_bridge_stats();CHECK(fs.committed_draws==1&&fs.quads==4&&fs.covered==288&&fs.transparent==201&&fs.foreground==87&&fs.changed==87&&fs.uncalibrated);
                CHECK(proc.rsx_indexed_bridge_stats()->triangles==4096&&proc.rsx_indexed_bridge_stats()->depth_passes==proc.rsx_indexed_bridge_stats()->fp_calls&&proc.rsx_indexed_bridge_stats()->fp_calls==116954);
                CHECK(m.read(put,4)==m.read(put+4,4)&&m.read(put+8,4)==0x11223344);
                CHECK(std::equal(torus_fp.begin(),torus_fp.end(),program.begin()+16));
                for(unsigned j=0;j<16;++j)CHECK(color[j]==oldc[j]&&depth[j]==oldz[j]&&program[j]==oldfp[j]&&color[n+16+j]==oldc[n+16+j]&&depth[n+16+j]==oldz[n+16+j]&&program[656+j]==oldfp[656+j]);
                std::vector<std::uint8_t> rgb(W*H*3);unsigned matching=0,nonzero=0;
                for(unsigned pidx=0;pidx<W*H;++pidx){const auto k=16+4*pidx;CHECK(color[k]==oldc[k]&&depth[k+3]==0);for(unsigned j=0;j<3;++j)rgb[pidx*3+j]=color[k+1+j];if(rgb[pidx*3]||rgb[pidx*3+1]||rgb[pidx*3+2])++nonzero;
                    const auto owner=be(own,4*pidx);if(owner<4096u||owner==UINT32_MAX){for(unsigned j=0;j<3;++j)CHECK(rgb[pidx*3+j]==expected[pidx*3+j]&&depth[k+j]==ez[4*pidx+j]);CHECK(depth[k+3]==ez[4*pidx+3]);++matching;}
                    else CHECK((be(depth,k)>>8)>=(be(ez,4*pidx)>>8));}
                CHECK(matching==W*H&&nonzero>50000);std::cout<<"actual owned committed sphere, torus and font pixels exact independent full scene="<<matching<<" nonzero RGB="<<nonzero<<"\n";
                write(outdir/"live-owned-three.rgb.bin",rgb);write(outdir/"live-owned-three.z24s8.bin",std::span<const std::uint8_t>(depth).subspan(16,n));
                std::ofstream probe(outdir/"live-owned-three.probe.txt");CHECK(probe);
                for(const auto& q:probes){probe<<q.quad<<" "<<q.x<<" "<<q.y<<" "<<q.u<<" "<<q.v<<" "<<q.sample<<" "<<q.mask;for(auto u:q.rgba)probe<<" "<<u;probe<<" "<<q.foreground;for(auto u:q.rgb)probe<<" "<<unsigned(u);probe<<"\n";}CHECK(probe);
            }else{CHECK(color==oldc&&depth==oldz&&program==oldfp&&!proc.rsx_fifo_stats().publishes&&!proc.rsx_indexed_bridge_stats()->committed_draws&&!proc.rsx_inline_literal_model()->committed_transfers&&m.read(put,4)>m.read(put+4,4));CHECK(m.read(put+4,4)==get_before&&m.read(put+8,4)==ref_before);CHECK(!proc.rsx_font_bridge_stats()->committed_draws);CHECK(proc.rsx_raster_state()->depth_test==old_depth&&proc.rsx_indexed_metadata()->disable_toggles==old_toggles);if(ref_profile())CHECK(proc.rsx_indexed_metadata()->reference_init==old_ref);const bool late=mode=="reference-font-refuse"||mode=="font-refuse"||mode=="depth-corrupt"||mode=="x-corrupt"||mode=="late-input";CHECK(calls==((late||mode=="indexed-refuse")?2u:0u)&&font_calls==(late?1u:0u));}
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    if(mode=="tail-state"||mode=="between-clear"){CHECK(proc.rsx_state_reject());CHECK(proc.rsx_state_reject()->method==(mode=="tail-state"?0x1740u:0x1d94u));}
    if(proc.rsx_state_reject())std::cout<<"reject "<<std::hex<<proc.rsx_state_reject()->method<<" "<<proc.rsx_state_reject()->value<<std::dec<<"\n";
    CHECK(saw);CHECK(r.cpu.reason==(successful()?Stop::guest_exit:Stop::model_limit));if(successful())CHECK(r.exit_status==0);
    std::cout<<"live indexed own fixture "<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" stop="<<name(r.cpu.reason)<<" committed="<<proc.rsx_fifo_stats().publishes<<" indexed callbacks="<<calls<<" font callbacks="<<font_calls<<"\n";
}
int main(int argc,char** argv){CHECK(argc==8||argc==9);sphere_fp=read(argv[6]);torus_fp=read(argv[7]);CHECK(sphere_fp.size()==640&&torus_fp.size()==640);auto owner=read(argv[3]),rgb=read(argv[4]),depth=read(argv[5]);CHECK(owner.size()==W*H*4&&rgb.size()==W*H*3&&depth.size()==W*H*4);if(argc==9){CHECK(std::string_view(argv[8])=="--reference-three");for(auto m:{"reference-three","reference-font-refuse"}){mode=m;run(std::filesystem::path(argv[1])/"reference-three.elf",argv[2],owner,rgb,depth);}}
    else {for(auto m:{"valid","late-tail","tail-state","between-clear","bad-blend","bad-count","two-only","late-input","indexed-refuse","font-refuse","depth-corrupt","x-corrupt"}){mode=m;run(std::filesystem::path(argv[1])/(((mode=="indexed-refuse"||mode=="font-refuse"||mode=="depth-corrupt"||mode=="x-corrupt")?std::string("valid"):std::string(mode))+".elf"),argv[2],owner,rgb,depth);}}std::cout<<"live indexed+font authored guest checks="<<checks<<"; not a physical frame or original guest transaction\n";}
