#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "indexed_draw_snapshot.hpp"
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
namespace ideal=cellseed::rsx_ideal_draw;
unsigned checks=0,calls=0;
std::string_view mode;
bool ref_test_active=false;
bool ref_profile(){return mode.starts_with("reference-");}
bool success(){return mode=="valid"||mode=="reference-valid"||mode=="reference-override";}
bool refuse_callback(){return mode=="callback-refuse"||mode=="reference-callback-refuse";}
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<mode<<":"<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr unsigned W=1280,H=720,P=5120;
constexpr std::uint64_t cb=Memory::rsx_local_base+0xf57afc0ull,db=Memory::rsx_local_base+0xee72f40ull,fpbase=Memory::rsx_local_base+0xee72c80ull,put=Memory::rsx_context_base+0x40;
std::vector<std::uint8_t> read(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);CHECK(f);return {std::istreambuf_iterator<char>(f),{}};}
void write(const std::filesystem::path& path,std::span<const std::uint8_t> a){std::ofstream f(path,std::ios::binary);CHECK(f);f.write(reinterpret_cast<const char*>(a.data()),static_cast<std::streamsize>(a.size()));CHECK(f);}
std::uint32_t be(std::span<const std::uint8_t> a,std::size_t n){return std::uint32_t(a[n])<<24|std::uint32_t(a[n+1])<<16|std::uint32_t(a[n+2])<<8|a[n+3];}
bool renderer(const RsxIndexedDraw& in,std::span<std::uint8_t> c,std::span<std::uint8_t> z,RsxIndexedRenderOutcome& out) noexcept {
    ++calls;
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
    if(ref_profile()){
        CHECK(in.indexed.reference_init);
        const auto& q=*in.indexed.reference_init;
        CHECK(q.uncalibrated_reference_init==(mode!="reference-override"));
        CHECK(q.uncalibrated_dither_quantization==(mode!="reference-override"));
        CHECK(q.raw[6]==(mode!="reference-override")&&q.raw[7]==0u);
        CHECK(q.origin[6]==(mode=="reference-override"?RsxToggleOrigin::guest_packet:RsxToggleOrigin::reference_init));
    }
    if(refuse_callback())return false;
    return true;
}
void run(const std::filesystem::path& fixture,const std::filesystem::path& outdir,std::span<const std::uint8_t> own,std::span<const std::uint8_t> expected,std::span<const std::uint8_t> ez){
    auto b=read(fixture);Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e);Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[12]=0x100000;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_rsx_shade_model_metadata());CHECK(proc.enable_rsx_front_face_metadata());CHECK(proc.enable_rsx_xrgb_descriptor_metadata());CHECK(proc.enable_rsx_texture_cache_metadata());CHECK(proc.enable_rsx_texture_descriptor_metadata());CHECK(proc.enable_generic_xrgb_preserve_clear());CHECK(proc.enable_rsx_depth_control_metadata());CHECK(proc.enable_rsx_viewport_clip_metadata());CHECK(proc.enable_rsx_inline_literal_transfer());CHECK(proc.enable_rsx_fragment_bind64_metadata());CHECK(proc.enable_rsx_indexed_metadata());CHECK(proc.enable_rsx_indexed_renderer(renderer));if(ref_profile()){CHECK(proc.enable_rsx_reference_init_ideal_rne());CHECK(!proc.enable_rsx_reference_init_ideal_rne());}CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;
    static constexpr unsigned n=static_cast<unsigned>(W*H*4);std::vector<std::uint8_t> oldc(n+32),oldz(n+32),oldfp(672),color(n+32),depth(n+32),program(672);bool saw=false;std::optional<RsxReferenceInit> old_ref;Lv2Result r{};std::uint64_t retired=0;calls=0;
    const auto snapshot=[&](auto base,std::vector<std::uint8_t>& out){CHECK(m.data_prefix(base,out.size(),false)==out.size());for(std::size_t i=0;i<out.size();++i)out[i]=static_cast<std::uint8_t>(m.read(base+i,1));};
    for(unsigned i=0;i<2000000;++i){std::uint32_t op=0;const bool actual=m.fetch32(p.pc,op)&&op==0x92550000u&&p.gpr[21]==put;
        if(actual){CHECK(!saw);saw=true;old_ref=proc.rsx_indexed_metadata()->reference_init;
            if(ref_profile()){CHECK(old_ref&&old_ref->raw[6]==1u&&old_ref->raw[7]==0u&&old_ref->context_id!=0u);CHECK(old_ref->origin[6]==RsxToggleOrigin::reference_init&&!old_ref->uncalibrated_reference_init&&!old_ref->uncalibrated_dither_quantization);CHECK(!proc.rsx_indexed_metadata()->packets&&!proc.rsx_indexed_metadata()->writes);}
            else if(ref_test_active)CHECK(!old_ref);
            snapshot(cb-16,oldc);snapshot(db-16,oldz);snapshot(fpbase-16,oldfp);}
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(actual){snapshot(cb-16,color);snapshot(db-16,depth);snapshot(fpbase-16,program);
            if(success()){
                CHECK(proc.rsx_fifo_stats().publishes==1&&proc.rsx_indexed_bridge_stats()->committed_draws==1&&proc.rsx_indexed_bridge_stats()->uncalibrated&&proc.rsx_inline_literal_model()->committed_transfers==7&&proc.rsx_inline_literal_model()->committed_words==19&&calls==1);
                if(ref_profile()){const auto& q=*proc.rsx_indexed_metadata()->reference_init;
                    CHECK(q.context_id==old_ref->context_id&&q.raw[6]==(mode!="reference-override"));
                    CHECK(q.uncalibrated_reference_init==(mode!="reference-override")&&q.uncalibrated_dither_quantization==(mode!="reference-override"));
                    for(unsigned slot=0;slot<8;++slot)CHECK(q.origin[slot]==(mode=="reference-override"?RsxToggleOrigin::guest_packet:RsxToggleOrigin::reference_init));}
                CHECK(proc.rsx_indexed_bridge_stats()->triangles==2048&&proc.rsx_indexed_bridge_stats()->depth_passes==proc.rsx_indexed_bridge_stats()->fp_calls&&proc.rsx_indexed_bridge_stats()->fp_calls>0);
                CHECK(m.read(put,4)==m.read(put+4,4)&&m.read(put+8,4)==0x11223344);
                for(unsigned j=0;j<16;++j)CHECK(color[j]==oldc[j]&&depth[j]==oldz[j]&&program[j]==oldfp[j]&&color[n+16+j]==oldc[n+16+j]&&depth[n+16+j]==oldz[n+16+j]&&program[656+j]==oldfp[656+j]);
                std::vector<std::uint8_t> rgb(W*H*3);unsigned matching=0,nonzero=0;
                for(unsigned pidx=0;pidx<W*H;++pidx){const auto k=16+4*pidx;CHECK(color[k]==oldc[k]&&depth[k+3]==0);for(unsigned j=0;j<3;++j)rgb[pidx*3+j]=color[k+1+j];if(rgb[pidx*3]||rgb[pidx*3+1]||rgb[pidx*3+2])++nonzero;
                    const auto owner=be(own,4*pidx);if(owner<2048u||owner==UINT32_MAX){for(unsigned j=0;j<3;++j)CHECK(rgb[pidx*3+j]==expected[pidx*3+j]&&depth[k+j]==ez[4*pidx+j]);++matching;}
                    else CHECK((be(depth,k)>>8)>=(be(ez,4*pidx)>>8));}
                CHECK(matching>800000&&nonzero>50000);std::cout<<"actual owned committed sphere pixels exact independent full scene subset="<<matching<<" nonzero RGB="<<nonzero<<"\n";
                const auto prefix=ref_profile()?std::string(mode):std::string("live-owned-sphere");
                write(outdir/(prefix+".rgb.bin"),rgb);write(outdir/(prefix+".z24s8.bin"),std::span<const std::uint8_t>(depth).subspan(16,n));
            }else{CHECK(color==oldc&&depth==oldz&&program==oldfp&&!proc.rsx_fifo_stats().publishes&&!proc.rsx_indexed_bridge_stats()->committed_draws&&!proc.rsx_inline_literal_model()->committed_transfers&&m.read(put,4)>m.read(put+4,4));CHECK(calls==(refuse_callback()?1u:0u));if(ref_test_active)CHECK(proc.rsx_indexed_metadata()->reference_init==old_ref);}
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(saw);CHECK(r.cpu.reason==(success()?Stop::guest_exit:Stop::model_limit));if(success())CHECK(r.exit_status==0);
    std::cout<<"live indexed own fixture "<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" stop="<<name(r.cpu.reason)<<" committed="<<proc.rsx_fifo_stats().publishes<<" callbacks="<<calls<<"\n";
}
int main(int argc,char** argv){
    CHECK(argc==6||argc==7);auto owner=read(argv[3]),rgb=read(argv[4]),depth=read(argv[5]);CHECK(owner.size()==W*H*4&&rgb.size()==W*H*3&&depth.size()==W*H*4);
    if(argc==7){ref_test_active=true;
        CHECK(std::string_view(argv[6])=="--reference-init");
        auto state=RsxReferenceInit::fresh(5);CHECK(!state.stage_draw(6,false));CHECK(!state.stage_draw(5,true));CHECK(!state.uncalibrated_reference_init);
        CHECK(state.stage_draw(5,false));CHECK(state.uncalibrated_reference_init&&state.uncalibrated_dither_quantization);
        const auto before=state;for(unsigned i=0;i<8;++i)CHECK(!state.write(i,2));CHECK(!state.write(7,1)&&state==before);
        CHECK(state.write(6,0)&&state.write(1,1)&&state.write(3,0)&&state.stage_draw(5,true));
        CHECK(state.uncalibrated_reference_init&&state.uncalibrated_dither_quantization&&state.raw[6]==0u);
        mode="strict-missing";run(std::filesystem::path(argv[1])/"reference-valid.elf",argv[2],owner,rgb,depth);
        for(auto m:{"reference-valid","reference-override","reference-bad-dither","reference-bad-mrt","reference-late-tail","reference-callback-refuse"}){
            mode=m;run(std::filesystem::path(argv[1])/((refuse_callback()?std::string("reference-valid"):std::string(mode))+".elf"),argv[2],owner,rgb,depth);
        }
    }else for(auto m:{"valid","late-tail","missing-toggle","callback-refuse"}){mode=m;run(std::filesystem::path(argv[1])/((refuse_callback()?std::string("valid"):std::string(mode))+".elf"),argv[2],owner,rgb,depth);}
    std::cout<<"live indexed authored guest checks="<<checks<<"; not a physical frame or original guest transaction\n";
}
