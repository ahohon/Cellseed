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
std::vector<std::uint8_t> sphere_fp,torus_fp,second_sphere_fp,second_torus_fp,second_rgb,second_depth;
std::string_view mode;
bool ref_profile(){return true;}
bool successful(){return true;}
bool fourth_mode(){return mode.starts_with("wait-fourth-");}
bool second_wait_mode(){return mode.starts_with("wait-fourth-wait2-");}
bool second_enqueue_mode(){return mode.starts_with("wait-fourth-enqueue-")||mode.starts_with("wait-fourth-put2-")||second_wait_mode();}
bool second_put_mode(){return mode.starts_with("wait-fourth-put2-")||second_wait_mode();}
bool completion_mode(){return mode.starts_with("completion-")||fourth_mode();}
bool wait_mode(){return mode.starts_with("wait-")||completion_mode();}
bool flip_success(){return mode=="valid"||wait_mode();}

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
        for(unsigned j=0;j<q.origin.size();++j)CHECK(q.origin[j]==(calls>2&&(j==1u||j==3u)?RsxToggleOrigin::guest_packet:RsxToggleOrigin::reference_init));}
    const auto& expected_program=calls==1?sphere_fp:calls==2?torus_fp:calls==3?second_sphere_fp:second_torus_fp;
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
    if((mode=="indexed-refuse"&&calls==2)||(mode=="wait-fourth-render-refused"&&calls==4))return false;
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
    if(mode=="font-refuse"||mode=="reference-font-refuse"||(mode=="wait-fourth-font-refused"&&font_calls==2))return false; // after all 3 scopes performed actual private work
    if(mode=="depth-corrupt")z[0]^=1;
    if(mode=="x-corrupt")c[0]^=1;
    return true;
}
struct Harness{
    Memory m{1u<<25};ElfResult e;Lv2Process proc;Ppu p;
    Harness(const std::vector<std::uint8_t>& b,bool enable,bool actual,bool stack_stat,bool availability,bool barrier,std::uint32_t index=255,bool pad_info=false)
      :e(load_elf(b,m,{false,true,false,true,true})),proc(e.tls){
        CHECK(e&&e.tls&&e.process_parameters);
        CHECK(m.enable_large_user_arena());if(actual)CHECK(m.enable_large_mmapper_quota() && m.enable_second_mmapper_rsx_io());
        CHECK(proc.enable_rsx_clear_state() && proc.enable_sparse_spinlock_initialize() &&
          proc.enable_mmapper_address_reservation() && proc.enable_sparse_spinlock_lock() &&
          proc.enable_sparse_spinlock_unlock() && proc.enable_mmapper_memory_object() &&
          proc.enable_mmapper_search_map() && proc.enable_mapped_lwmutex_create() &&
          proc.enable_mapped_lwmutex_lock() && proc.enable_initial_tls_lwmutex_create());
        if(enable)CHECK(proc.enable_tls_ro_lwmutex_attributes() && !proc.enable_tls_ro_lwmutex_attributes());
        if(actual){
          CHECK(proc.enable_rsxtimestamp_ram_output() && proc.enable_rsxtimestamp_virtual_chmod() &&
          proc.enable_initial_tls_second_lwmutex_create() && proc.enable_initial_tls_third_lwmutex_create() &&
          proc.enable_mapped_lwmutex_recursive_lock() && proc.enable_mapped_lwmutex_recursive_unlock() &&
          proc.enable_rsxtimestamp_virtual_fstat() && proc.enable_rsxtimestamp_virtual_lseek() &&
          proc.enable_mapped_lwmutex_final_unlock() && proc.enable_initial_tls_second_lwmutex_lock() &&
          proc.enable_rsxtimestamp_stdout_fstat_error() && proc.enable_initial_tls_owned_lwmutex_operations() &&
          proc.enable_rsxtimestamp_mapped_tty_capture() && proc.enable_rsxtimestamp_mapped_ramfs_append() &&
          proc.enable_rsxtimestamp_disconnected_pad_io() && proc.enable_extended_mmapper_allocation() &&
          proc.enable_second_mmapper_search_map() && proc.enable_second_mmapper_gcm_io() && proc.enable_gcm_label_address());
        }
        if(barrier)CHECK(proc.enable_rsx_idle_barrier_model(index));
        if(pad_info)CHECK(proc.enable_rsxtimestamp_disconnected_pad_info());
        if(availability)CHECK(proc.enable_virtual_video_availability());
        if(stack_stat)CHECK(proc.enable_stdout_fstat_owned_stack() && !proc.enable_stdout_fstat_owned_stack());
        CHECK(proc.imports().bind(b,m,true).empty());
        p.pc=e.entry;p.gpr[2]=e.toc;
        for(unsigned i=24;i<32;++i)p.gpr[11]=(p.gpr[11]<<8)|b[i];
        p.gpr[7]=CellTls::thread;p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;
        p.gpr[10]=e.tls->memsz;p.gpr[12]=e.process_parameters->malloc_pagesize;
        CHECK(m.map_main_stack(e.process_parameters->primary_stacksize));p.gpr[1]=Memory::initial_sp;
        const std::array<std::string_view,1> args{"rsxtest.elf"};CHECK(install_entry_arguments(p,m,args,{}));
        CHECK(proc.prepare_sparse_main_tls(p,m,e));
    }
    void trap(std::uint32_t nid){
        for(std::size_t i=0;i<proc.imports().count();++i){
            const auto pc=PrxImports::arena+i*PrxImports::stride+8;
            auto imp=proc.imports().at_trap(pc);
            if(imp&&imp->nid==nid && imp->library=="cellSysutil"){p.pc=pc;return;}
        }
        std::abort();
    }
};
constexpr std::uint64_t ea=0x20100000,bank=0x60300000;
constexpr unsigned n=1280*720*4;
struct Span {std::uint64_t base,size;};
constexpr std::array<Span,12> spans{{
    {cb,n},{db,n},{fpbase,640},
    {Memory::rsx_local_base+0xee62c00ull,65536},
    {Memory::rsx_local_base+0xee46280ull,6144*2},{Memory::rsx_local_base+0xee49300ull,1058*48},
    {Memory::rsx_local_base+0xee36580ull,6144*2},{Memory::rsx_local_base+0xee39600ull,1089*48},
    {Memory::rsx_local_base+0xee62b80ull,80},{Memory::rsx_local_base+0xee5eb00ull,16384},
    {Memory::rsx_local_base+0xee5ba80ull,192},{Memory::rsx_local_base+0xee59a00ull,128}}};
constexpr Span font_color{Memory::rsx_local_base+0xee55980ull,256};
std::vector<std::uint8_t> snapshot(const Memory& m,Span s){
    auto at=s.base-16;const auto len=s.size+32;
    CHECK(!(len%8)&&m.data_prefix(at,len,false)==len);
    std::vector<std::uint8_t> b(static_cast<std::size_t>(len));
    for(std::size_t i=0;i<b.size();i+=8){auto q=m.read(at+i,8);for(unsigned j=0;j<8;++j)b[i+j]=static_cast<std::uint8_t>(q>>(56-8*j));}
    return b;
}
std::array<std::uint32_t,1024> labels(const Memory& m){
    std::array<std::uint32_t,1024> b{};
    for(std::size_t i=0;i<b.size();++i)b[i]=static_cast<std::uint32_t>(m.read(bank+4*i,4));
    return b;
}
constexpr std::array<std::uint32_t,12> tail_words{
    0x41710,0,0x41714,0,0x41714,0,0x41714,0,0x41d6c,0xfe0,0x41d70,0x10000};
constexpr std::array<std::uint32_t,12> idle_words{
    0x41d6c,0xff0,0x41d70,0x10000,0x40064,0xff0,0x40068,1,0x41d6c,0xff0,0x41d70,0x20000};
unsigned count_cache(std::span<const std::uint8_t> fifo){
    unsigned count=0,pos=0,packets=0;
    while(pos<fifo.size()){
        const auto w=be(fifo,pos);pos+=4;
        if(!w)continue;
        const auto cnt=(w>>18)&0x7ffu,method=w&0xffffu;
        CHECK(cnt&&cnt*4u<=fifo.size()-pos);
        if(method==0x1710||method==0x1714)count+=cnt;
        ++packets;pos+=cnt*4u;
    }
    CHECK(packets==226);return count;
}
void run_original(const std::vector<std::uint8_t>& b,const std::filesystem::path& outdir,
                  std::span<const std::uint8_t> fifo,std::span<const std::uint8_t> expected,std::span<const std::uint8_t> ez){
    Harness h(b,true,true,true,true,true,255,true);
    auto& p=h.p;auto& m=h.m;auto& proc=h.proc;
    CHECK(proc.enable_rsx_shade_model_metadata());CHECK(proc.enable_rsx_front_face_metadata());
    CHECK(proc.enable_rsx_xrgb_descriptor_metadata());CHECK(proc.enable_rsx_texture_cache_metadata());
    CHECK(proc.enable_rsx_texture_descriptor_metadata());CHECK(proc.enable_generic_xrgb_preserve_clear());
    CHECK(proc.enable_rsx_depth_control_metadata());CHECK(proc.enable_rsx_viewport_clip_metadata());
    CHECK(proc.enable_rsx_inline_literal_transfer());CHECK(proc.enable_rsx_fragment_bind64_metadata());
    CHECK(proc.enable_rsx_indexed_metadata());CHECK(proc.enable_rsx_indexed_renderer(renderer,2));
    CHECK(!proc.enable_rsx_indexed_backend_label_model(254));
    CHECK(proc.enable_rsx_font_metadata());CHECK(proc.enable_rsx_font_renderer(font_renderer));
    CHECK(proc.enable_rsx_reference_init_ideal_rne());CHECK(proc.enable_gcm_sdk_flip_enqueue());
    CHECK(!proc.enable_rsx_indexed_backend_label_model(1)&&!proc.enable_rsx_indexed_backend_label_model(255)&&!proc.enable_rsx_indexed_backend_label_model(256));
    if(mode!="gate-off"){CHECK(proc.enable_rsx_indexed_backend_label_model(254));CHECK(!proc.enable_rsx_indexed_backend_label_model(254));}
    if(mode!="flip-gate-off"){CHECK(proc.enable_rsx_indexed_flip_submission());CHECK(!proc.enable_rsx_indexed_flip_submission());}

    if(wait_mode()){CHECK(proc.enable_gcm_indexed_wait_flip_enqueue());CHECK(!proc.enable_gcm_indexed_wait_flip_enqueue());}
    if(completion_mode()&&mode!="completion-gate-off"){
        CHECK(proc.enable_rsx_indexed_flip_completion_model());CHECK(!proc.enable_rsx_indexed_flip_completion_model());
        if(fourth_mode()){
            if(mode!="wait-fourth-gate-off"){CHECK(proc.enable_rsx_indexed_second_draw());CHECK(!proc.enable_rsx_indexed_second_draw());CHECK(!proc.enable_rsx_indexed_wait_acquire_prefix());}
        }else if(mode!="completion-acquire-gate-off"){CHECK(proc.enable_rsx_indexed_wait_acquire_prefix());CHECK(!proc.enable_rsx_indexed_wait_acquire_prefix());}
    }
    if(second_enqueue_mode()&&mode!="wait-fourth-enqueue-gate-off"){CHECK(proc.enable_gcm_indexed_second_flip_enqueue());CHECK(!proc.enable_gcm_indexed_second_flip_enqueue());}
    if(second_put_mode()&&mode!="wait-fourth-put2-gate-off"){CHECK(proc.enable_rsx_indexed_second_flip_submission());CHECK(!proc.enable_rsx_indexed_second_flip_submission());}
    if(second_wait_mode()&&mode!="wait-fourth-wait2-gate-off"){CHECK(proc.enable_gcm_indexed_second_wait_flip_enqueue());CHECK(!proc.enable_gcm_indexed_second_wait_flip_enqueue());}
    CHECK(p.enable_analytical_vrsqrte());CHECK(p.enable_mfocrf_defined_mask());CHECK(p.enable_analytical_vrefp());
    bool first=false,second=false,finished=false,flip_enqueued=false,third=false;std::uint64_t retired=0;Lv2Result r{};
    std::optional<std::array<std::uint32_t,1024>> pending_labels;std::optional<std::uint64_t> pending_clock;

    unsigned post_label_load=0,post_imports=0;calls=font_calls=0;probes.clear();
    const auto cache_count=count_cache(fifo);
    for(unsigned i=0;i<10000000;++i){
        std::uint32_t op=0;bool fetch=m.fetch32(p.pc,op);
        const auto pc=p.pc;
        const bool actual=fetch&&pc==0x1afb8&&op==0x913f0000u&&p.gpr[31]==put;
        if(actual&&!first){
            CHECK(retired==7672&&m.read(put,4)==0x1000&&m.read(put+4,4)==0x1000);
            for(unsigned k=0;k<idle_words.size();++k)CHECK(m.read(ea+0x1000+4*k,4)==idle_words[k]);
            r=proc.run(p,m,1);retired+=r.cpu.retired;
            CHECK(r.cpu.reason==Stop::budget&&proc.rsx_fifo_stats().publishes==1&&m.read(put+4,4)==0x1030&&m.read(bank+0xff0,4)==2u);
            first=true;continue;
        }
        if(actual&&!second){
            CHECK(first&&!finished&&retired==5212038&&proc.import_calls()==153&&p.gpr[9]==0x1cec&&m.read(put,4)==0x1030&&m.read(put+4,4)==0x1030&&m.read(put+8,4)==UINT32_MAX);
            CHECK(p.uncalibrated_vrsqrte_used()&&p.uncalibrated_vrefp_used()&&p.mfocrf_undefined_representative_used());
            CHECK(fifo.size()==815*4);
            for(unsigned k=0;k<fifo.size()/4;++k)CHECK(m.read(ea+0x1030+4*k,4)==be(fifo,4*k));
            for(unsigned k=0;k<tail_words.size();++k)CHECK(m.read(ea+0x1cbc+4*k,4)==tail_words[k]);
            auto label_before=labels(m);CHECK(label_before[4*254]==0&&label_before[4*255]==2u);
            std::array<std::vector<std::uint8_t>,spans.size()> before;
            for(unsigned z=0;z<spans.size();++z)before[z]=snapshot(m,spans[z]);
            const auto font_before=snapshot(m,font_color);
            const auto old_ref=proc.rsx_indexed_metadata()->reference_init;
            const auto old_depth=proc.rsx_raster_state()->depth_test;
            const auto old_toggles=proc.rsx_indexed_metadata()->disable_toggles;
            const auto old_cache=proc.rsx_indexed_metadata()->cache_generation;
            CHECK(old_ref&&old_ref->raw[6]==1u&&!old_ref->uncalibrated_reference_init&&!old_ref->uncalibrated_dither_quantization&&!old_cache);
            auto change=[&](unsigned io,std::uint32_t value){m.write(ea+io,4,value);};
            // Each failure case is a separate original replay with a
            // deliberately perturbed queued RAM packet, never the ELF.
            // The one successful run has no mutation at any point.
            if(mode=="bad-invalidate-header")change(0x1cbc,0x41714u);
            if(mode=="bad-invalidate-value")change(0x1cc8,1u);
            if(mode=="bad-last-invalidate")change(0x1cd4,0x41710u);
            if(mode=="misaligned-label")change(0x1ce0,0xfe4u);
            if(mode=="wrong-label-owner")change(0x1ce0,0xff0u);
            if(mode=="bad-label-release")change(0x1ce4,0x40068u);
            if(mode=="truncated-label")p.gpr[9]=0x1ce8u;
            if(mode=="late-ref"){change(0x1cec,0x40050u);change(0x1cf0,0x12345678u);
                m.write(Memory::rsx_device_base+8,4,ea+0x1cf4);p.gpr[9]=0x1cf4u;}
            const auto final_put=p.gpr[9];
            std::vector<std::uint32_t> queued;
            for(unsigned io=0x1030;io<final_put;io+=4)queued.push_back(static_cast<std::uint32_t>(m.read(ea+io,4)));
            r=proc.run(p,m,1);retired+=r.cpu.retired;second=true;
            for(unsigned k=0;k<queued.size();++k)CHECK(m.read(ea+0x1030+4*k,4)==queued[k]);
            if(!successful()){
                CHECK(r.cpu.reason==Stop::model_limit&&r.cpu.retired==1&&retired==5212039&&m.read(put,4)==final_put&&m.read(put+4,4)==0x1030&&m.read(put+8,4)==UINT32_MAX&&proc.rsx_fifo_stats().publishes==1);
                CHECK(labels(m)==label_before&&proc.rsx_indexed_metadata()->reference_init==old_ref&&proc.rsx_indexed_metadata()->cache_generation==old_cache&&proc.rsx_indexed_metadata()->disable_toggles==old_toggles&&proc.rsx_raster_state()->depth_test==old_depth);
                CHECK(proc.rsx_indexed_bridge_stats()->committed_draws==0&&proc.rsx_font_bridge_stats()->committed_draws==0&&proc.rsx_inline_literal_model()->committed_transfers==0);
                CHECK(!proc.rsx_indexed_backend_label_model()||!proc.rsx_indexed_backend_label_model()->committed);
                for(unsigned z=0;z<spans.size();++z)CHECK(snapshot(m,spans[z])==before[z]);
                CHECK(snapshot(m,font_color)==font_before);
                const auto& rej=proc.rsx_state_reject();CHECK(rej);
                const auto callback_refusal=mode=="font-refuse"||mode=="depth-corrupt"||mode=="x-corrupt";
                CHECK(calls==(callback_refusal||mode=="indexed-refuse"?2u:0u)&&font_calls==(callback_refusal?1u:0u));
                if(!callback_refusal&&mode!="indexed-refuse"){
                    const auto io=mode=="gate-off"||mode=="bad-invalidate-header"?0x1cbcu:mode=="bad-invalidate-value"?0x1cc4u:mode=="bad-last-invalidate"?0x1cd4u:mode=="misaligned-label"||mode=="wrong-label-owner"?0x1cdcu:mode=="bad-label-release"||mode=="truncated-label"?0x1ce4u:0x1cecu;
                    CHECK(rej->io==io);
                }
                std::cout<<"original replay negative "<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" natural refusal io="<<std::hex<<rej->io<<" method="<<rej->method<<" value="<<rej->value<<std::dec<<" callbacks="<<calls<<"+"<<font_calls<<" new commits=0 full guarded A/Z/FP/sources/labels unchanged\n";
                return;
            }
            if(r.cpu.reason!=Stop::budget&&proc.rsx_state_reject()){
                const auto& j=*proc.rsx_state_reject();std::cerr<<"unexpected original reject IO="<<std::hex<<j.io<<" method="<<j.method<<" value="<<j.value<<std::dec<<"\n";
            }
            CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&retired==5212039&&proc.rsx_fifo_stats().publishes==2);
            CHECK(m.read(put,4)==0x1cec&&m.read(put+4,4)==0x1cec&&m.read(put+8,4)==UINT32_MAX&&calls==2&&font_calls==1);
            const auto& model=proc.rsx_indexed_backend_label_model();CHECK(model&&model->committed);
            const auto& w=*model->committed;
            CHECK(w.context_id==old_ref->context_id&&w.input_get==0x1030&&w.tail_io==0x1cbc&&w.output_get==0x1cec&&w.invalidations==4);
            CHECK(w.release.index==254&&w.release.encoded==0x10000&&w.release.before==0&&w.release.value==1u);
            label_before[4*254]=1u;CHECK(labels(m)==label_before);
            CHECK(proc.rsx_indexed_metadata()->cache_generation==cache_count);
            const auto& q=*proc.rsx_indexed_metadata()->reference_init;
            CHECK(q.context_id==w.context_id&&q.raw[6]==1u&&q.raw[1]==1u&&q.raw[3]==0u&&q.uncalibrated_reference_init&&q.uncalibrated_dither_quantization);
            for(unsigned slot=0;slot<8;++slot)CHECK(q.origin[slot]==(slot==1u||slot==3u?RsxToggleOrigin::guest_packet:RsxToggleOrigin::reference_init));
            CHECK(proc.rsx_raster_state()->depth_test==0u&&proc.rsx_indexed_metadata()->disable_toggles[1]==1u&&proc.rsx_indexed_metadata()->disable_toggles[3]==0u);
            const auto& is=*proc.rsx_indexed_bridge_stats();const auto& fs=*proc.rsx_font_bridge_stats();
            CHECK(is.committed_draws==2&&is.triangles==4096&&is.depth_passes==116954&&is.fp_calls==116954&&is.uncalibrated);
            CHECK(fs.committed_draws==1&&fs.quads==4&&fs.covered==288&&fs.transparent==201&&fs.foreground==87&&fs.changed==87&&fs.uncalibrated);
            CHECK(proc.rsx_inline_literal_model()->committed_transfers==14&&proc.rsx_inline_literal_model()->committed_words==38);
            auto color=snapshot(m,spans[0]),depth=snapshot(m,spans[1]),program=snapshot(m,spans[2]);
            for(unsigned z=3;z<spans.size();++z){CHECK(snapshot(m,spans[z])==before[z]);}
            CHECK(snapshot(m,font_color)==font_before);
            for(unsigned j=0;j<16;++j)CHECK(color[j]==before[0][j]&&depth[j]==before[1][j]&&program[j]==before[2][j]&&color[n+16+j]==before[0][n+16+j]&&depth[n+16+j]==before[1][n+16+j]&&program[656+j]==before[2][656+j]);
            CHECK(std::equal(torus_fp.begin(),torus_fp.end(),program.begin()+16));
            std::vector<std::uint8_t> rgb(W*H*3);unsigned nonzero=0;
            for(unsigned px=0;px<W*H;++px){
                const auto k=16+4*px;CHECK(color[k]==before[0][k]);
                for(unsigned j=0;j<3;++j)rgb[px*3+j]=color[k+1+j];
                CHECK(rgb[px*3]==expected[px*3]&&rgb[px*3+1]==expected[px*3+1]&&rgb[px*3+2]==expected[px*3+2]);
                CHECK(be(depth,k)==be(ez,4*px));if(rgb[px*3]||rgb[px*3+1]||rgb[px*3+2])++nonzero;
            }
            CHECK(nonzero==90143);
            std::cout<<"ORIGINAL second PUT committed retired="<<retired<<" imports="<<proc.import_calls()<<" GET=PUT1cec, actual 815 FIFO words/226 packets, invalidations="<<cache_count<<" including 4 terminal, label254 0->1 (model), 921600 RGB/depth pixels exact independent model, nonzero="<<nonzero<<"\n";
            finished=true;continue;
        }
        if(finished&&actual){
            CHECK(flip_enqueued&&!third&&proc.rsx_fifo_stats().publishes==2&&!proc.rsx_indexed_pending_flip());
            const auto prior_get=m.read(put+4,4),prior_put=m.read(put,4),prior_ref=m.read(put+8,4);
            auto next_put=p.gpr[9],current=m.read(Memory::rsx_device_base+8,4);
            CHECK(prior_get==0x1cecu&&prior_put==prior_get&&prior_ref==UINT32_MAX&&next_put==0x1d04u&&current==ea+next_put);
            constexpr std::array<std::uint32_t,6> original{0x00040a74u,1u,0x00040310u,0u,0x0004feacu,0u};
            std::vector<std::uint8_t> real_fifo;
            for(unsigned k=0;k<original.size();++k){
                const auto io=prior_get+4u*k;const auto raw=m.read_rsx_io_word(static_cast<std::uint32_t>(io));
                CHECK(raw&&*raw==original[k]&&*raw==m.read(ea+io,4));
                for(unsigned j=0;j<4;++j)real_fifo.push_back(static_cast<std::uint8_t>(*raw>>(24-8*j)));
            }
            if(flip_success())write(outdir/"actual-third-fifo.bin",real_fifo);
            // Separate replay controls perturb only this queued RAM and/or
            // modeled owned backing after the actual prior complete draw.
            if(mode=="flip-bad-depth")m.write(ea+prior_get+4u,4,0u);
            if(mode=="flip-bad-blend")m.write(ea+prior_get+12u,4,1u);
            if(mode=="flip-bad-header")m.write(ea+prior_get+16u,4,0x0004feadu);
            if(mode=="flip-wrong-id")m.write(ea+prior_get+20u,4,1u);
            if(mode=="flip-truncated"){next_put-=4;p.gpr[9]=next_put;}
            if(mode=="flip-late-tail"){m.write(ea+next_put,4,0x00040050u);m.write(ea+next_put+4u,4,0x12345678u);next_put+=8u;
                p.gpr[9]=next_put;current+=8u;m.write(Memory::rsx_device_base+8,4,current);}
            if(mode=="flip-label-stale")m.write(bank+0xfe0,4,2u);
            if(mode=="flip-current-stale"){current+=4u;m.write(Memory::rsx_device_base+8,4,current);}
            std::vector<std::uint32_t> queued;
            for(auto io=prior_get;io<next_put;io+=4)queued.push_back(static_cast<std::uint32_t>(m.read(ea+io,4)));
            const auto old_ref=proc.rsx_indexed_metadata()->reference_init;
            const auto old_index=*proc.rsx_indexed_metadata();
            const auto old_raster=*proc.rsx_raster_state();
            const auto old_label=labels(m);
            const auto old_clock=proc.clock_us();
            CHECK(old_ref&&old_ref->raw[1]==1&&old_ref->raw[6]==1&&old_raster.depth_test==0u);
            const auto d=*proc.display_setup()->buffers[proc.flip_append()->last_id];
            CHECK(d.offset==*proc.rsx_surface_state()->offset[0]&&d.pitch==*proc.rsx_surface_state()->pitch[0]&&d.width==proc.rsx_surface_state()->width&&d.height==proc.rsx_surface_state()->height);
            const auto old_append=*proc.flip_append();
            std::array<std::vector<std::uint8_t>,spans.size()> before;
            for(unsigned z=0;z<spans.size();++z)before[z]=snapshot(m,spans[z]);
            const auto font_before=snapshot(m,font_color);
            std::cout<<"THIRD actual guest own PUT pre PC="<<std::hex<<pc<<" opcode="<<op<<" PUT=GET="<<prior_get<<" next PUT="<<next_put<<" CURRENT="<<current<<" REF="<<prior_ref<<" registered display id="<<old_append.last_id<<" offset="<<d.offset<<" pitch="<<d.pitch<<std::dec<<" dimensions="<<d.width<<"x"<<d.height<<" retired_before="<<retired<<"\n";
            r=proc.run(p,m,1);retired+=r.cpu.retired;third=true;
            const bool yes=flip_success();
            CHECK(r.cpu.reason==(yes?Stop::budget:Stop::model_limit)&&r.cpu.retired==1&&m.read(put,4)==next_put&&m.read(put+4,4)==(yes?next_put:prior_get)&&m.read(put+8,4)==prior_ref);
            CHECK(proc.rsx_fifo_stats().publishes==(yes?3u:2u)&&proc.rsx_indexed_bridge_stats()->committed_draws==2&&proc.rsx_font_bridge_stats()->committed_draws==1&&proc.rsx_inline_literal_model()->committed_transfers==14&&calls==2&&font_calls==1);
            CHECK(labels(m)==old_label&&proc.clock_us()==old_clock&&proc.rsx_indexed_metadata()->cache_generation==old_index.cache_generation);
            CHECK(proc.flip_append()->commands==old_append.commands&&proc.flip_append()->last_ea==old_append.last_ea&&proc.flip_append()->last_id==old_append.last_id);
            CHECK(proc.flip_waiting()->status_known&&!proc.flip_waiting()->done&&proc.flip_waiting()->resets==1&&!proc.flip_waiting()->completed_queries);
            CHECK(m.read(Memory::rsx_device_base+8,4)==current);
            for(unsigned z=0;z<spans.size();++z)CHECK(snapshot(m,spans[z])==before[z]);
            CHECK(snapshot(m,font_color)==font_before);
            for(unsigned k=0;k<queued.size();++k)CHECK(m.read(ea+prior_get+4u*k,4)==queued[k]);
            const auto& qi=*proc.rsx_indexed_metadata();
            const auto& qr=*proc.rsx_raster_state();
            auto expected_ref=*old_ref;auto expected_toggles=old_index.disable_toggles;
            if(yes){CHECK(expected_ref.write(1u,0u));expected_toggles[1]=0u;}
            CHECK(qi.reference_init==expected_ref&&qi.disable_toggles==expected_toggles&&qr.depth_test==(yes?1u:0u));
            CHECK(qi.packets==old_index.packets+(yes?1u:0u)&&qi.writes==old_index.writes+(yes?1u:0u)&&qr.packets==old_raster.packets+(yes?1u:0u)&&qr.writes==old_raster.writes+(yes?1u:0u));
            CHECK(qi.clip_planes==old_index.clip_planes&&qi.index_offset==old_index.index_offset&&qi.index_dma==old_index.index_dma&&
                  qi.candidate_count==old_index.candidate_count&&qi.candidate_min==old_index.candidate_min&&qi.candidate_max==old_index.candidate_max&&qi.candidate_ranges==old_index.candidate_ranges&&qi.attribute_mask==old_index.attribute_mask);
            CHECK(qr.color_mask==old_raster.color_mask&&qr.mrt_mask==old_raster.mrt_mask&&qr.viewport_horizontal==old_raster.viewport_horizontal&&qr.viewport_vertical==old_raster.viewport_vertical&&
                  qr.clip_min==old_raster.clip_min&&qr.clip_max==old_raster.clip_max&&qr.clear_color==old_raster.clear_color&&qr.depth_func==old_raster.depth_func&&qr.shade_model==old_raster.shade_model&&
                  qr.front_face==old_raster.front_face&&qr.z_min_max_control==old_raster.z_min_max_control&&qr.viewport_transform==old_raster.viewport_transform&&qr.viewport_clips==old_raster.viewport_clips&&
                  qr.fragment_texture_invalidation_generation==old_raster.fragment_texture_invalidation_generation&&qr.vertex_texture_invalidation_generation==old_raster.vertex_texture_invalidation_generation);
            if(yes){
                const auto& pending=proc.rsx_indexed_pending_flip();CHECK(pending);
                CHECK(pending->context_id==old_ref->context_id&&pending->input_get==prior_get&&pending->flip_io==0x1cfcu&&pending->guest_get==next_put&&pending->guest_put==next_put&&pending->guest_ref==prior_ref);
                CHECK(pending->selected.id==0u&&pending->selected.descriptor==d&&pending->backend_index==254u&&pending->backend_value==1u&&
                      pending->uncalibrated_render&&pending->uncalibrated_reference_init&&pending->uncalibrated_dither_quantization);
                pending_labels=old_label;pending_clock=old_clock;
                std::cout<<"THIRD original flip submission committed only restores + pending record; 24 bytes, GET=PUT1d04, all guarded sources/labels/clock unchanged, WAITING; no display/timing/completion\n";
                continue;
            }
            CHECK(!proc.rsx_indexed_pending_flip()&&proc.rsx_state_reject());
            const auto& j=*proc.rsx_state_reject();
            const auto expected_io=(mode=="flip-bad-depth"||mode=="flip-truncated"||mode=="flip-late-tail"||mode=="flip-current-stale")?prior_get:
                mode=="flip-bad-blend"?prior_get+8u:prior_get+16u;
            CHECK(j.io==expected_io);
            if(mode=="flip-gate-off"){CHECK(j.method==0xfeacu&&j.staged_indexed_metadata&&j.staged_indexed_metadata->disable_toggles[1]==0u);}
            std::cout<<"THIRD negative "<<mode<<" refusal io="<<std::hex<<j.io<<" method="<<j.method<<" value="<<j.value<<std::dec<<" no new commit, full guarded bytes/state/labels/GET/REF unchanged, WAITING\n";
            break;
        }
        if(finished){
            if(const auto* imp=proc.imports().at_trap(pc)){++post_imports;
                std::cout<<"POST original import "<<imp->library<<":"<<std::hex<<imp->nid<<" pc="<<pc<<" r3="<<p.gpr[3]<<" r4="<<p.gpr[4]<<" r5="<<p.gpr[5]<<" r6="<<p.gpr[6]<<std::dec<<" retired_before="<<retired<<"\n";}
            if(const auto* imp=proc.imports().at_trap(pc);imp&&imp->gcm_wait_flip()&&wait_mode()){
                CHECK(third&&flip_enqueued&&retired==5212283&&proc.import_calls()==157&&proc.rsx_indexed_pending_flip());
                constexpr auto context=Memory::rsx_device_base;
                const auto current=m.read(context+8,4);
                CHECK(current==ea+0x1d04&&p.gpr[3]==context);
                if(mode=="wait-bad-context")p.gpr[3]=context+4u;
                if(mode=="wait-high-context")p.gpr[3]=(std::uint64_t{1}<<32)|context;
                if(mode=="wait-bad-callback")m.write(context+12,4,0);
                if(mode=="wait-stale-current")m.write(context+8,4,current+4u);
                if(mode=="wait-stale-owner-label")m.write(bank+0xfe0,4,0u);
                if(mode=="wait-stale-flip-id")m.write(current-4,4,1u);
                if(mode=="wait-stale-get")m.write(put+4,4,0x1cecu);
                if(mode=="wait-short-range")m.write(context+4,4,current+8u);
                const auto old_registers=p.gpr;const auto old_wait_labels=labels(m);
                const auto old_clock=proc.clock_us();
                std::array<std::uint32_t,7> old_words{};
                for(unsigned j=0;j<old_words.size();++j)old_words[j]=static_cast<std::uint32_t>(m.read(current-8+4*j,4));
                std::array<std::uint32_t,4> old_context{};
                for(unsigned j=0;j<old_context.size();++j)old_context[j]=static_cast<std::uint32_t>(m.read(context+4*j,4));
                std::array<std::uint32_t,3> old_control{};
                for(unsigned j=0;j<old_control.size();++j)old_control[j]=static_cast<std::uint32_t>(m.read(put+4*j,4));
                std::array<std::vector<std::uint8_t>,spans.size()> save;
                for(unsigned z=0;z<spans.size();++z)save[z]=snapshot(m,spans[z]);
                const auto save_font=snapshot(m,font_color);
                const auto old_pending=*proc.rsx_indexed_pending_flip();
                if(completion_mode())CHECK(!proc.deliver_rsx_indexed_completion(p,m,old_pending.context_id,old_pending.selected.id,old_pending.flip_io));
                r=proc.run(p,m,1);retired+=r.cpu.retired;
                const bool yes=mode=="wait-valid"||completion_mode();
                const bool preflight=mode=="wait-bad-callback"||mode=="wait-stale-get"||mode=="wait-short-range";
                CHECK(r.cpu.reason==(yes?Stop::budget:Stop::model_limit)&&r.cpu.retired==(preflight?0u:1u)&&retired==(preflight?5212283u:5212284u)&&proc.import_calls()==(preflight?157u:158u));
                CHECK(p.gpr==old_registers&&labels(m)==old_wait_labels&&proc.clock_us()==old_clock);
                CHECK(proc.rsx_fifo_stats().publishes==3&&proc.flip_waiting()->status_known&&!proc.flip_waiting()->done);
                const auto& pending=*proc.rsx_indexed_pending_flip();
                CHECK(pending.context_id==old_pending.context_id&&pending.selected.descriptor==old_pending.selected.descriptor&&pending.guest_put==old_pending.guest_put&&pending.guest_ref==old_pending.guest_ref&&pending.flip_io==old_pending.flip_io&&pending.backend_index==old_pending.backend_index&&pending.backend_value==old_pending.backend_value);
                for(unsigned j=0;j<old_context.size();++j)CHECK(m.read(context+4*j,4)==old_context[j]+(yes&&j==2?12u:0u));
                for(unsigned j=0;j<old_control.size();++j)CHECK(m.read(put+4*j,4)==old_control[j]);
                if(yes){old_words[2]=0x00080064u;old_words[3]=0x10u;old_words[4]=0;CHECK(proc.gcm_indexed_wait_flip_ea()==current);}
                else CHECK(!proc.gcm_indexed_wait_flip_ea());
                for(unsigned j=0;j<old_words.size();++j)CHECK(m.read(current-8+4*j,4)==old_words[j]);
                for(unsigned z=0;z<spans.size();++z)CHECK(snapshot(m,spans[z])==save[z]);
                CHECK(snapshot(m,font_color)==save_font);
                std::cout<<"INDEXED WAIT "<<mode<<" outcome="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<proc.import_calls()<<" controls/labels/clock/guarded bytes/void registers unchanged, no completion\n";
                if(yes){
                    auto expected_labels=old_wait_labels;
                    const bool deliver=completion_mode()&&mode!="completion-gate-off"&&mode!="completion-no-event"&&mode!="wait-fourth-no-completion";
                    const bool acquire=mode=="completion-valid"||mode=="completion-event-controls";
                    if(completion_mode()){
                        const auto context_id=old_pending.context_id,buffer_id=old_pending.selected.id,flip_io=old_pending.flip_io;
                        const auto unchanged=[&](){
                            CHECK(!proc.flip_waiting()->done&&proc.rsx_indexed_pending_flip()&&proc.clock_us()==old_clock);
                            CHECK(!proc.rsx_indexed_flip_completion_model()||!proc.rsx_indexed_flip_completion_model()->completed);
                            CHECK(proc.rsx_fifo_stats().publishes==3&&p.gpr==old_registers);
                            CHECK(m.read(put,4)==0x1d04u&&m.read(put+4,4)==0x1d04u&&m.read(put+8,4)==UINT32_MAX);
                        };
                        if(mode=="completion-event-controls"){
                            Ppu foreign;Memory foreign_mem{4096};
                            CHECK(!proc.deliver_rsx_indexed_completion(foreign,m,context_id,buffer_id,flip_io));
                            CHECK(!proc.deliver_rsx_indexed_completion(p,foreign_mem,context_id,buffer_id,flip_io));
                            CHECK(!proc.deliver_rsx_indexed_completion(p,m,context_id+1u,buffer_id,flip_io));
                            CHECK(!proc.deliver_rsx_indexed_completion(p,m,context_id,buffer_id+1u,flip_io));
                            CHECK(!proc.deliver_rsx_indexed_completion(p,m,context_id,buffer_id,flip_io+4u));
                            CHECK(!proc.advance_to(old_clock+1u));unchanged();
                            const auto refuse_mutation=[&](std::uint64_t at,std::uint32_t value){
                                const auto before=m.read(at,4);CHECK(before!=value);m.write(at,4,value);
                                const auto labels_before=labels(m);
                                CHECK(!proc.deliver_rsx_indexed_completion(p,m,context_id,buffer_id,flip_io));
                                CHECK(m.read(at,4)==value&&labels(m)==labels_before&&proc.clock_us()==old_clock&&p.gpr==old_registers);
                                m.write(at,4,before);unchanged();
                            };
                            refuse_mutation(current,0x00040064u);refuse_mutation(current+4u,0x20u);refuse_mutation(current+8u,1u);
                            refuse_mutation(current-8u,0x0004feadu);refuse_mutation(current-4u,1u);
                            refuse_mutation(bank+0x10u,0u);refuse_mutation(bank+0x14u,0u);refuse_mutation(bank+0xfe0u,2u);
                            refuse_mutation(context+8u,static_cast<std::uint32_t>(current+16u));refuse_mutation(context+12u,0u);
                            refuse_mutation(put+4u,0x1cecu);refuse_mutation(put+8u,0u);refuse_mutation(put,0x1cecu);
                            CHECK(labels(m)==old_wait_labels);for(unsigned z=0;z<spans.size();++z)CHECK(snapshot(m,spans[z])==save[z]);
                        }
                        if(deliver){
                            CHECK(proc.deliver_rsx_indexed_completion(p,m,context_id,buffer_id,flip_io));
                            CHECK(!proc.deliver_rsx_indexed_completion(p,m,context_id,buffer_id,flip_io));
                            expected_labels[4]=0u;
                            const auto& c=proc.rsx_indexed_flip_completion_model()->completed;CHECK(c&&c->logical_only&&c->wait_ea==current);
                            CHECK(c->submission.context_id==context_id&&c->submission.selected.id==buffer_id&&c->submission.selected.descriptor==old_pending.selected.descriptor&&c->submission.flip_io==flip_io&&c->submission.guest_put==0x1d04u);
                            for(unsigned slot_word=0;slot_word<4;++slot_word)CHECK(c->previous_slot[slot_word]==old_wait_labels[4u+slot_word]);
                            CHECK(!proc.rsx_indexed_flip_completion_model()->acquired&&proc.rsx_indexed_pending_flip()&&proc.flip_waiting()->done);
                            CHECK(proc.flip_waiting()->completed_queries==0&&proc.flip_waiting()->waiting_queries==0);
                            CHECK(proc.clock_us()==old_clock&&p.gpr==old_registers&&labels(m)==expected_labels&&proc.rsx_fifo_stats().publishes==3);
                            for(unsigned z=0;z<spans.size();++z)CHECK(snapshot(m,spans[z])==save[z]);
                            CHECK(snapshot(m,font_color)==save_font);
                            for(unsigned j=0;j<old_words.size();++j)CHECK(m.read(current-8+4*j,4)==old_words[j]);
                            CHECK(m.read(put,4)==0x1d04u&&m.read(put+4,4)==0x1d04u&&m.read(put+8,4)==UINT32_MAX&&m.read(context+8,4)==current+12u);
                            std::cout<<"INDEXED explicit logical completion buffer0 after wait append: slot1 value0 only, DONE, no guest poll/clock/IRQ/present\n";
                        }else if(mode=="completion-gate-off"){
                            CHECK(!proc.deliver_rsx_indexed_completion(p,m,context_id,buffer_id,flip_io));unchanged();
                        }
                    }
                    bool next_put=false;std::vector<std::uint8_t> batch;
                    std::uint32_t next_published=0x2928u;
                    std::array<std::vector<std::uint8_t>,spans.size()> fourth_before;
                    std::vector<std::uint8_t> fourth_font_before;
                    std::vector<std::uint32_t> queued_after_mutation;
                    const auto& d1=*proc.display_setup()->buffers[1];
                    CHECK(d1.offset==0xf1f6f80u&&d1.pitch==5120u&&d1.width==W&&d1.height==H);
                    const auto before_buffer_1=snapshot(m,{Memory::rsx_local_base+static_cast<std::uint64_t>(d1.offset),n});
                    const auto old_surface=*proc.rsx_surface_state();const auto old_raster=*proc.rsx_raster_state();
                    const auto old_indexed=*proc.rsx_indexed_metadata();const auto old_inline=*proc.rsx_inline_literal_model();const auto old_clear=*proc.rsx_clear_state();
                    for(unsigned j=0;j<1000000;++j){
                        const auto pc2=p.pc;
                        if(const auto* next=proc.imports().at_trap(pc2))std::cout<<"WAIT NEXT import "<<next->library<<":"<<std::hex<<next->nid<<" pc="<<pc2<<" r3="<<p.gpr[3]<<" r4="<<p.gpr[4]<<std::dec<<" retired_before="<<retired<<"\n";
                        std::uint32_t op2=0;
                        if(m.fetch32(pc2,op2)&&pc2==0x1afb8&&op2==0x913f0000u&&p.gpr[31]==put){
                            CHECK(!next_put&&retired==5253250&&proc.import_calls()==170&&m.read(put,4)==0x1d04u&&m.read(put+4,4)==0x1d04u&&p.gpr[9]==0x2928u);
                            next_put=true;
                            std::cout<<"WAIT NEXT PUT prior="<<std::hex<<m.read(put+4,4)<<" next="<<p.gpr[9]<<std::dec<<" retired="<<retired<<"\n";
                            for(std::uint32_t io=0x1d04u;io<0x2928u;io+=4){
                                const auto word=m.read_rsx_io_word(io);CHECK(word&&m.read(ea+io,4)==*word);
                                for(unsigned k=0;k<4;++k)batch.push_back(static_cast<std::uint8_t>(*word>>(24-8*k)));
                            }
                            CHECK(batch.size()==777u*4u&&be(batch,0)==0x80064u&&be(batch,4)==0x10u&&be(batch,8)==0u&&be(batch,0x3c)==d1.offset);
                            CHECK(be(batch,batch.size()-16)==0x41d6cu&&be(batch,batch.size()-12)==0xfe0u&&be(batch,batch.size()-8)==0x41d70u&&be(batch,batch.size()-4)==0x20000u);
                            write(outdir/"actual-fourth-fifo.bin",batch);
                            if(mode=="completion-bad-header")m.write(ea+0x1d04u,4,0x00040064u);
                            if(mode=="completion-bad-offset")m.write(ea+0x1d08u,4,0x20u);
                            if(mode=="completion-bad-value")m.write(ea+0x1d0cu,4,1u);
                            if(mode=="completion-stale-slot"){m.write(bank+0x10u,4,1u);expected_labels[4]=1u;}
                            if(mode=="completion-stale-owner-label"){m.write(bank+0xfe0u,4,2u);expected_labels[4*254]=2u;}
                            if(mode=="completion-truncated"){p.gpr[9]=0x1d0cu;next_published=0x1d0cu;}
                            if(mode=="wait-fourth-bad-target")m.write(ea+0x1d40u,4,old_pending.selected.descriptor.offset);
                            if(mode=="wait-fourth-late-label")m.write(ea+0x2924u,4,0x30000u);
                            if(mode=="wait-fourth-bad-acquire")m.write(ea+0x1d0cu,4,1u);
                            if(completion_mode()){
                                for(unsigned z=0;z<spans.size();++z)fourth_before[z]=snapshot(m,spans[z]);
                                fourth_font_before=snapshot(m,font_color);
                                for(std::uint32_t io=0x1d04u;io<0x2928u;io+=4)queued_after_mutation.push_back(static_cast<std::uint32_t>(m.read(ea+io,4)));
                            }
                        }
                        r=proc.run(p,m,1);retired+=r.cpu.retired;
                        if((fourth_mode()&&next_put)||r.cpu.reason!=Stop::budget)break;
                    }
                    std::cout<<"WAIT NEXT natural stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" detail="<<r.cpu.detail<<" CURRENT="<<m.read(context+8,4)<<" PUT="<<m.read(put,4)<<" GET="<<m.read(put+4,4)<<std::dec<<" publishes="<<proc.rsx_fifo_stats().publishes<<"\n";
                    if(fourth_mode()){
                    CHECK(next_put&&r.cpu.retired==1&&retired==5253251&&proc.import_calls()==170);
                    const bool good=mode=="wait-fourth-valid"||second_enqueue_mode();
                    CHECK(r.cpu.reason==(good?Stop::budget:Stop::model_limit)&&r.cpu.pc==(good?0x1afbcu:0x1afb8u));
                    CHECK(m.read(put,4)==0x2928u&&m.read(put+4,4)==(good?0x2928u:0x1d04u)&&m.read(put+8,4)==UINT32_MAX);
                    CHECK(proc.rsx_fifo_stats().publishes==(good?4u:3u)&&proc.flip_waiting()->done==deliver&&proc.clock_us()==old_clock);
                    CHECK(proc.rsx_indexed_second_draw().has_value()==good&&proc.rsx_indexed_pending_flip().has_value()!=good);
                    CHECK(proc.flip_append()->commands==1u&&proc.flip_waiting()->waiting_queries==0&&proc.flip_waiting()->completed_queries==0);
                    auto post=expected_labels;
                    if(good){
                        CHECK(calls==4&&font_calls==2&&proc.rsx_indexed_bridge_stats()->committed_draws==4&&proc.rsx_font_bridge_stats()->committed_draws==2);
                        CHECK(proc.rsx_indexed_backend_label_model()->committed->release.value==1u&&proc.rsx_indexed_second_draw()->release.value==2u&&proc.rsx_indexed_second_draw()->release.before==1u);
                        CHECK(proc.rsx_indexed_flip_completion_model()->completed&&proc.rsx_indexed_flip_completion_model()->acquired);
                        const auto a=*proc.rsx_indexed_flip_completion_model()->acquired;CHECK(a.input_get==0x1d04u&&a.output_get==0x1d10u&&a.guest_put==0x2928u&&a.buffer_id==0u);
                        CHECK(proc.rsx_surface_state()->offset[0]==d1.offset&&proc.rsx_inline_literal_model()->committed_transfers==old_inline.committed_transfers+14u&&proc.rsx_inline_literal_model()->committed_words==old_inline.committed_words+38u);
                        post[4*254]=2u;auto c=snapshot(m,{Memory::rsx_local_base+static_cast<std::uint64_t>(d1.offset),n});auto z=snapshot(m,spans[1]);
                        CHECK(c.size()==n+32&&z.size()==n+32&&second_rgb.size()==W*H*3&&second_depth.size()==n);
                        for(unsigned k=0;k<W*H;++k){CHECK(c[16+4*k]==before_buffer_1[16+4*k]);for(unsigned l=0;l<3;++l)CHECK(c[17+4*k+l]==second_rgb[3*k+l]);for(unsigned l=0;l<4;++l)CHECK(z[16+4*k+l]==second_depth[4*k+l]);}
                        CHECK(std::equal(c.begin(),c.begin()+16,before_buffer_1.begin())&&std::equal(c.end()-16,c.end(),before_buffer_1.end()-16));
                        CHECK(std::equal(z.begin(),z.begin()+16,fourth_before[1].begin())&&std::equal(z.end()-16,z.end(),fourth_before[1].end()-16));
                        for(unsigned k=3;k<spans.size();++k)CHECK(snapshot(m,spans[k])==fourth_before[k]);
                        auto fp=snapshot(m,spans[2]);CHECK(std::equal(second_torus_fp.begin(),second_torus_fp.end(),fp.begin()+16));
                        CHECK(std::equal(fp.begin(),fp.begin()+16,fourth_before[2].begin())&&std::equal(fp.end()-16,fp.end(),fourth_before[2].end()-16));
                        std::vector<std::uint8_t> rgb;rgb.reserve(W*H*3);for(unsigned pixel=0;pixel<W*H;++pixel)for(unsigned l=0;l<3;++l)rgb.push_back(c[17+4*pixel+l]);write(outdir/"live-second.rgb.bin",rgb);write(outdir/"live-second.depth.bin",std::span<const std::uint8_t>(z).subspan(16,n));write(outdir/"live-first.xrgb.bin",std::span<const std::uint8_t>(fourth_before[0]).subspan(16,n));
                        std::cout<<"FOURTH committed exact original buffer1 RGB/Z vs independent oracle, 921600 pixels and guarded sources; no second flip\n";
                    }else{
                        for(unsigned k=0;k<spans.size();++k)CHECK(snapshot(m,spans[k])==fourth_before[k]);
                        CHECK(snapshot(m,{Memory::rsx_local_base+static_cast<std::uint64_t>(d1.offset),n})==before_buffer_1);
                        CHECK(!proc.rsx_indexed_flip_completion_model()->acquired&&proc.rsx_indexed_backend_label_model()->committed->release.value==1u);
                        CHECK(proc.rsx_indexed_bridge_stats()->committed_draws==2&&proc.rsx_font_bridge_stats()->committed_draws==1);
                        CHECK(proc.rsx_surface_state()->offset==old_surface.offset&&proc.rsx_raster_state()->depth_test==old_raster.depth_test&&proc.rsx_indexed_metadata()->reference_init==old_indexed.reference_init&&proc.rsx_indexed_metadata()->cache_generation==old_indexed.cache_generation&&proc.rsx_inline_literal_model()->committed_transfers==old_inline.committed_transfers&&proc.rsx_inline_literal_model()->committed_words==old_inline.committed_words&&proc.rsx_clear_state()->clears==old_clear.clears);
                        CHECK(calls==((mode=="wait-fourth-render-refused"||mode=="wait-fourth-font-refused")?4u:2u));CHECK(font_calls==(mode=="wait-fourth-font-refused"?2u:1u));
                        const auto j=*proc.rsx_state_reject();std::cout<<"FOURTH refusal io="<<std::hex<<j.io<<" method="<<j.method<<" value="<<j.value<<std::dec<<"\n";
                    }
                    CHECK(labels(m)==post&&snapshot(m,spans[0])==fourth_before[0]&&snapshot(m,font_color)==fourth_font_before);
                    for(unsigned k=0;k<queued_after_mutation.size();++k)CHECK(m.read(ea+0x1d04u+4u*k,4)==queued_after_mutation[k]);
                    if(second_enqueue_mode()){
                        const auto after_a=snapshot(m,spans[0]),after_b=snapshot(m,{Memory::rsx_local_base+static_cast<std::uint64_t>(d1.offset),n}),after_z=snapshot(m,spans[1]);
                        bool found=false;
                        for(unsigned k=0;k<10000;++k){
                            if(const auto* imp3=proc.imports().at_trap(p.pc);imp3&&imp3->nid==0xdc09357eu){found=true;break;}
                            r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(r.cpu.reason==Stop::budget);
                        }
                        CHECK(found&&retired==5253450&&proc.import_calls()==172&&p.gpr[4]==1u&&p.gpr[3]==context);
                        CHECK(m.read(context+8,4)==ea+0x2938u&&m.read(put,4)==0x2928u&&m.read(put+4,4)==0x2928u);
                        CHECK(!proc.flip_waiting()->done&&proc.flip_waiting()->completed_queries==1&&proc.flip_waiting()->resets==2);
                        if(mode=="wait-fourth-enqueue-stale-label")m.write(bank+0xfe0u,4,1u);
                        if(mode=="wait-fourth-enqueue-wrong-id")p.gpr[4]=0u;
                        auto prior_labels=labels(m);
                        const auto old0=m.read(ea+0x2938u,4),old1=m.read(ea+0x293cu,4);
                        const bool appended=mode=="wait-fourth-enqueue-valid"||second_put_mode();
                        r=proc.run(p,m,1);retired+=r.cpu.retired;
                        CHECK(r.cpu.reason==(appended?Stop::budget:Stop::model_limit)&&retired==5253451&&proc.import_calls()==173);
                        CHECK(proc.flip_append()->commands==(appended?2u:1u)&&proc.flip_append()->last_id==(appended?1u:0u));
                        CHECK(m.read(context+8,4)==ea+(appended?0x2940u:0x2938u));
                        CHECK(m.read(ea+0x2938u,4)==(appended?0x0004feacu:old0)&&m.read(ea+0x293cu,4)==(appended?1u:old1));
                        CHECK(proc.rsx_fifo_stats().publishes==4&&m.read(put,4)==0x2928u&&m.read(put+4,4)==0x2928u&&!proc.rsx_indexed_pending_flip());
                        CHECK(labels(m)==prior_labels&&snapshot(m,spans[0])==after_a&&snapshot(m,{Memory::rsx_local_base+static_cast<std::uint64_t>(d1.offset),n})==after_b&&snapshot(m,spans[1])==after_z);
                        CHECK(calls==4&&font_calls==2&&!proc.flip_waiting()->done&&proc.clock_us()==old_clock);
                        std::cout<<"SECOND SDK ENQUEUE "<<mode<<" result="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<proc.import_calls()<<" current="<<std::hex<<m.read(context+8,4)<<" put="<<m.read(put,4)<<" get="<<m.read(put+4,4)<<std::dec<<" publications=4; no second publication or completion\n";
                        if(appended){
                            bool fifth=false;
                            for(unsigned k=0;k<10000;++k){
                                std::uint32_t op=0;
                                if(m.fetch32(p.pc,op)&&p.pc==0x1afb8&&op==0x913f0000u&&p.gpr[31]==put){
                                    fifth=true;CHECK(p.gpr[9]==0x2940u&&m.read(put,4)==0x2928u&&m.read(put+4,4)==0x2928u);
                                    std::vector<std::uint8_t> real;
                                    for(unsigned io=0x2928;io<0x2940;io+=4){
                                        auto w=m.read_rsx_io_word(io);CHECK(w&&m.read(ea+io,4)==*w);
                                        for(unsigned j=0;j<4;++j)real.push_back(static_cast<std::uint8_t>(*w>>(24-8*j)));
                                    }
                                    CHECK(real.size()==24u&&be(real,0)==0x00040a74u&&be(real,4)==1u&&be(real,8)==0x00040310u&&be(real,12)==0u&&be(real,16)==0x0004feacu&&be(real,20)==1u);
                                    write(outdir/"actual-fifth-fifo.bin",real);
                                    if(mode=="wait-fourth-put2-wrong-id")m.write(ea+0x293cu,4,0u);
                                    if(mode=="wait-fourth-put2-label-stale"){m.write(bank+0xfe0u,4,1u);prior_labels=labels(m);}
                                }
                                r=proc.run(p,m,1);retired+=r.cpu.retired;
                                if(fifth||r.cpu.reason!=Stop::budget)break;
                            }
                            std::cout<<"FIFTH observed stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<std::dec<<"\n";
                            const bool admitted=mode=="wait-fourth-put2-valid"||second_wait_mode();
                            CHECK(fifth&&r.cpu.reason==(admitted?Stop::budget:Stop::model_limit)&&r.cpu.pc==(admitted?0x1afbcu:0x1afb8u)&&retired==5253515u&&proc.import_calls()==175u);
                            CHECK(m.read(put,4)==0x2940u&&m.read(put+4,4)==(admitted?0x2940u:0x2928u)&&proc.rsx_fifo_stats().publishes==(admitted?5u:4u)&&proc.rsx_indexed_pending_flip().has_value()==admitted);
                            if(admitted){
                                const auto& pending=*proc.rsx_indexed_pending_flip();
                                CHECK(pending.selected.id==1&&pending.selected.descriptor==d1&&pending.input_get==0x2928u&&pending.flip_io==0x2938u&&pending.guest_put==0x2940u&&pending.guest_get==0x2940u&&pending.backend_index==254u&&pending.backend_value==2u);
                                CHECK(pending.uncalibrated_render&&pending.uncalibrated_reference_init&&pending.uncalibrated_dither_quantization);
                                CHECK(proc.rsx_raster_state()->depth_test==1u&&proc.rsx_indexed_metadata()->reference_init->raw[1]==0u);
                                CHECK(proc.rsx_indexed_flip_completion_model()->completed->submission.selected.id==0u&&proc.rsx_indexed_flip_completion_model()->acquired->buffer_id==0u);
                            }
                            CHECK(!proc.flip_waiting()->done&&proc.flip_waiting()->resets==2u&&proc.flip_waiting()->completed_queries==1u&&proc.clock_us()==old_clock);
                            CHECK(labels(m)==prior_labels&&snapshot(m,spans[0])==after_a&&snapshot(m,{Memory::rsx_local_base+static_cast<std::uint64_t>(d1.offset),n})==after_b&&snapshot(m,spans[1])==after_z);
                            std::cout<<"FIFTH actual PUT "<<(admitted?"pending logical id1":"refusal")<<" retired="<<retired<<" imports="<<proc.import_calls()<<" put="<<std::hex<<m.read(put,4)<<" get="<<m.read(put+4,4)<<std::dec<<" publications="<<proc.rsx_fifo_stats().publishes<<"; no second completion\n";
                            if(second_wait_mode()){
                                bool found_wait=false;
                                for(unsigned k=0;k<10000;++k){
                                    if(const auto* imp=proc.imports().at_trap(p.pc);imp&&imp->nid==0x983fb9aau){found_wait=true;break;}
                                    r=proc.run(p,m,1);retired+=r.cpu.retired;CHECK(r.cpu.reason==Stop::budget);
                                }
                                CHECK(found_wait&&retired==5253535u&&proc.import_calls()==175u&&p.pc==0x1ff04c8u&&p.gpr[3]==context);
                                CHECK(m.read(context+8,4)==ea+0x2940u&&m.read(put,4)==0x2940u&&m.read(put+4,4)==0x2940u);
                                CHECK(proc.gcm_indexed_wait_flip_ea()&&*proc.gcm_indexed_wait_flip_ea()==ea+0x1d04u&&!proc.gcm_indexed_second_wait_flip_ea());
                                const auto historical_wait=*proc.gcm_indexed_wait_flip_ea();
                                const auto history=*proc.rsx_indexed_flip_completion_model()->completed;
                                const auto previous_acquire=*proc.rsx_indexed_flip_completion_model()->acquired;
                                const auto pending=*proc.rsx_indexed_pending_flip();
                                if(mode=="wait-fourth-wait2-bad-context")p.gpr[3]=context+4u;
                                if(mode=="wait-fourth-wait2-label-stale"){m.write(bank+0xfe0u,4,1u);prior_labels=labels(m);}
                                if(mode=="wait-fourth-wait2-history-stale")m.write(ea+0x1d0cu,4,1u);
                                const auto historical_acquire_word=m.read(ea+0x1d0cu,4);
                                const auto registers=p.gpr;
                                const auto prev0=m.read(ea+0x2940u,4),prev1=m.read(ea+0x2944u,4),prev2=m.read(ea+0x2948u,4);
                                const auto guard_before=m.read(ea+0x293cu,4),guard_after=m.read(ea+0x294cu,4);
                                const bool queued=mode=="wait-fourth-wait2-valid";
                                r=proc.run(p,m,1);retired+=r.cpu.retired;
                                CHECK(r.cpu.reason==(queued?Stop::budget:Stop::model_limit)&&retired==5253536u&&proc.import_calls()==176u);
                                CHECK(m.read(context+8,4)==ea+(queued?0x294cu:0x2940u));
                                CHECK(m.read(ea+0x2940u,4)==(queued?0x00080064u:prev0)&&m.read(ea+0x2944u,4)==(queued?0x10u:prev1)&&m.read(ea+0x2948u,4)==(queued?0u:prev2));
                                CHECK(m.read(ea+0x293cu,4)==guard_before&&m.read(ea+0x294cu,4)==guard_after&&m.read(ea+0x1d0cu,4)==historical_acquire_word);
                                CHECK(proc.gcm_indexed_second_wait_flip_ea().has_value()==queued&&(!queued||*proc.gcm_indexed_second_wait_flip_ea()==ea+0x2940u));
                                CHECK(*proc.gcm_indexed_wait_flip_ea()==historical_wait&&proc.rsx_indexed_flip_completion_model()->completed->wait_ea==history.wait_ea&&proc.rsx_indexed_flip_completion_model()->completed->submission.selected.id==0u);
                                CHECK(proc.rsx_indexed_flip_completion_model()->acquired->input_get==previous_acquire.input_get&&proc.rsx_indexed_flip_completion_model()->acquired->guest_put==previous_acquire.guest_put);
                                CHECK(proc.rsx_indexed_pending_flip()->selected.id==1&&proc.rsx_indexed_pending_flip()->selected.descriptor==pending.selected.descriptor&&proc.rsx_indexed_pending_flip()->guest_put==pending.guest_put);
                                CHECK(!proc.deliver_rsx_indexed_completion(p,m,pending.context_id,1u,pending.flip_io));
                                CHECK(p.gpr==registers&&!proc.flip_waiting()->done&&proc.flip_waiting()->resets==2u&&proc.flip_waiting()->completed_queries==1u&&proc.clock_us()==old_clock);
                                CHECK(m.read(put,4)==0x2940u&&m.read(put+4,4)==0x2940u&&proc.rsx_fifo_stats().publishes==5);
                                CHECK(labels(m)==prior_labels&&snapshot(m,spans[0])==after_a&&snapshot(m,{Memory::rsx_local_base+static_cast<std::uint64_t>(d1.offset),n})==after_b&&snapshot(m,spans[1])==after_z);
                                std::cout<<"SECOND WAIT "<<mode<<" result="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<proc.import_calls()<<" current="<<std::hex<<m.read(context+8,4)<<" put="<<m.read(put,4)<<" get="<<m.read(put+4,4)<<std::dec<<" publications=5; no second completion\n";
                            }
                        }
                    }
                    return;

                    }
                    CHECK(next_put&&r.cpu.reason==Stop::model_limit&&retired==5253251&&proc.import_calls()==170&&r.cpu.pc==0x1afb8u&&r.cpu.opcode==0x913f0000u);
                    const auto boundary=acquire?0x1d10u:0x1d04u;
                    CHECK(m.read(put,4)==next_published&&m.read(put+4,4)==boundary&&m.read(put+8,4)==UINT32_MAX&&m.read(context+8,4)==ea+0x2928u);
                    CHECK(proc.rsx_fifo_stats().publishes==3&&proc.flip_waiting()->status_known&&proc.flip_waiting()->done==deliver&&proc.clock_us()==old_clock);
                    CHECK(proc.flip_waiting()->waiting_queries==0&&proc.flip_waiting()->completed_queries==0&&labels(m)==expected_labels&&calls==2&&font_calls==1);
                    CHECK(proc.rsx_indexed_pending_flip().has_value()!=acquire);
                    if(proc.rsx_indexed_pending_flip())CHECK(proc.rsx_indexed_pending_flip()->selected.id==0u);
                    CHECK(snapshot(m,spans[0])==save[0]&&snapshot(m,spans[1])==save[1]&&snapshot(m,{Memory::rsx_local_base+static_cast<std::uint64_t>(d1.offset),n})==before_buffer_1);
                    CHECK(proc.rsx_state_reject()&&proc.rsx_state_reject()->io==boundary);
                    if(completion_mode()){
                        const auto& model=proc.rsx_indexed_flip_completion_model();
                        CHECK(model.has_value()==(mode!="completion-gate-off"));
                        if(model){CHECK(model->acquired.has_value()==acquire&&model->completed.has_value()==deliver);}
                        if(acquire){
                            const auto& a=*model->acquired;CHECK(a.context_id==old_pending.context_id&&a.input_get==0x1d04u&&a.output_get==0x1d10u&&a.guest_put==0x2928u&&a.guest_ref==UINT32_MAX&&a.buffer_id==0u);
                            CHECK(proc.rsx_state_reject()->method==0x194u&&proc.rsx_state_reject()->value==0xfeed0000u);
                        }
                        for(unsigned z=0;z<spans.size();++z)CHECK(snapshot(m,spans[z])==fourth_before[z]);
                        CHECK(snapshot(m,font_color)==fourth_font_before);
                        for(unsigned k=0;k<queued_after_mutation.size();++k)CHECK(m.read(ea+0x1d04u+4u*k,4)==queued_after_mutation[k]);
                        const auto terminal=proc.run(p,m,1);CHECK(terminal.cpu.reason==Stop::model_limit&&terminal.cpu.retired==0);
                        CHECK(!proc.deliver_rsx_indexed_completion(p,m,old_pending.context_id,old_pending.selected.id,old_pending.flip_io));
                        CHECK(m.read(put+4,4)==boundary&&labels(m)==expected_labels&&proc.clock_us()==old_clock&&proc.rsx_fifo_stats().publishes==3);
                        std::cout<<"INDEXED acquire result "<<mode<<" GET="<<std::hex<<boundary<<std::dec<<" completed="<<deliver<<" acquired="<<acquire<<" all input/attachment/FIFO bytes and labels preserved by acquire/refusal, no fourth publication or second rendered frame\n";
                    }else std::cout<<"Fourth original 777 words (3108 bytes) with queued acquire, buffer1 surface and label254 value2; no draw consumed or new render, guard A0/A1/Z unchanged\n";
                }
                return;
            }
            if(const auto* imp=proc.imports().at_trap(pc);imp&&imp->gcm_sdk_flip()){
                CHECK(!flip_enqueued&&proc.flip_append()->commands==0&&proc.flip_waiting()->status_known&&!proc.flip_waiting()->done&&p.gpr[3]==Memory::rsx_device_base&&p.gpr[4]==0);
                const auto current=m.read(Memory::rsx_device_base+8,4),prior_put=m.read(put,4),prior_get=m.read(put+4,4),prior_ref=m.read(put+8,4);
                const auto begin=m.read(Memory::rsx_device_base,4),end=m.read(Memory::rsx_device_base+4,4),callback=m.read(Memory::rsx_device_base+12,4);
                CHECK(current>=ea+prior_get&&prior_put==prior_get&&prior_get==0x1cecu&&prior_ref==UINT32_MAX);
                const auto old_labels=labels(m);const auto old_ref=proc.rsx_indexed_metadata()->reference_init;
                const auto before=m.read(current-4,4),after=m.read(current+8,4);
                for(auto io=prior_get;io<current-ea;io+=4)std::cout<<"PRE-APPEND original CPU queue io="<<std::hex<<io<<" word="<<m.read(ea+io,4)<<std::dec<<"\n";
                const auto prior_prefix_count=static_cast<unsigned>((current-ea-prior_get)/4u);
                CHECK(prior_prefix_count<=16u);
                std::vector<std::uint32_t> prefix;
                for(auto io=prior_get;io<current-ea;io+=4)prefix.push_back(static_cast<std::uint32_t>(m.read(ea+io,4)));
                r=proc.run(p,m,1);retired+=r.cpu.retired;
                CHECK(r.cpu.reason==Stop::budget&&r.cpu.retired==1&&p.gpr[3]==0u&&m.read(current,4)==0x0004feacu&&m.read(current+4,4)==0u&&m.read(current-4,4)==before&&m.read(current+8,4)==after);
                CHECK(proc.flip_append()->commands==1&&proc.flip_append()->last_ea==current&&proc.flip_append()->last_id==0u);
                CHECK(m.read(Memory::rsx_device_base+8,4)==current+8&&m.read(Memory::rsx_device_base,4)==begin&&m.read(Memory::rsx_device_base+4,4)==end&&m.read(Memory::rsx_device_base+12,4)==callback);
                CHECK(m.read(put,4)==prior_put&&m.read(put+4,4)==prior_get&&m.read(put+8,4)==prior_ref&&proc.rsx_fifo_stats().publishes==2&&labels(m)==old_labels&&proc.rsx_indexed_metadata()->reference_init==old_ref&&!proc.flip_waiting()->done);
                for(unsigned k=0;k<prefix.size();++k)CHECK(m.read(ea+prior_get+4*k,4)==prefix[k]);
                std::cout<<"SDK authentic enqueue admitted: current "<<std::hex<<current<<"->"<<current+8<<" FEAC/id0; PUT/GET/REF/history/labels/status preserved"<<std::dec<<" retired="<<retired<<" imports="<<proc.import_calls()<<"\n";
                flip_enqueued=true;continue;
            }
            if(fetch&&(op>>26)==32){const auto ra=(op>>16)&31u;const auto address=(ra?p.gpr[ra]:0)+static_cast<std::uint64_t>(static_cast<std::int16_t>(op));
                if(address==bank+0xfe0){++post_label_load;CHECK(m.read(address,4)==1u);}}
        }
        r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(first&&second&&finished&&flip_enqueued&&third);
    if(flip_success()){
        CHECK(r.cpu.reason==Stop::unhandled_import&&retired==5212284&&proc.import_calls()==158&&r.cpu.pc==0x1ff04c8u&&r.cpu.opcode==0x44000002u&&r.cpu.detail==0x983fb9aau&&
              m.read(put,4)==0x1d04u&&m.read(put+4,4)==0x1d04u&&m.read(put+8,4)==UINT32_MAX&&proc.rsx_fifo_stats().publishes==3);
        CHECK(proc.rsx_indexed_pending_flip()&&proc.flip_waiting()->status_known&&!proc.flip_waiting()->done);
        CHECK(pending_labels&&labels(m)==*pending_labels&&pending_clock&&proc.clock_us()==*pending_clock);
        const auto* stop=proc.imports().at_trap(r.cpu.pc);CHECK(stop&&stop->gcm_wait_flip()&&p.gpr[3]==Memory::rsx_device_base);
    }else{
        CHECK(r.cpu.reason==Stop::model_limit&&retired==5212263&&proc.import_calls()==157&&r.cpu.pc==0x1afb8&&r.cpu.opcode==0x913f0000u&&
              m.read(put+4,4)==0x1cecu&&m.read(put+8,4)==UINT32_MAX&&proc.rsx_fifo_stats().publishes==2&&!proc.rsx_indexed_pending_flip());
    }
    CHECK(post_label_load==0&&post_imports==(flip_success()?5u:4u));
    CHECK(proc.flip_append()&&proc.flip_append()->commands==1&&proc.flip_waiting()&&proc.flip_waiting()->status_known&&!proc.flip_waiting()->done);
    std::cout<<"ORIGINAL natural next stop="<<name(r.cpu.reason)<<" retired="<<retired<<" imports="<<proc.import_calls()<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" detail="<<r.cpu.detail<<" PUT="<<m.read(put,4)<<" GET="<<m.read(put+4,4)<<std::dec<<" publishes="<<proc.rsx_fifo_stats().publishes<<" post-label-loads="<<post_label_load<<" post-imports="<<post_imports<<"\n";
    if(const auto* imp=proc.imports().at_trap(r.cpu.pc))std::cout<<"NEXT import "<<imp->library<<":"<<std::hex<<imp->nid<<" r3="<<p.gpr[3]<<" r4="<<p.gpr[4]<<" r5="<<p.gpr[5]<<" r6="<<p.gpr[6]<<std::dec<<"\n";
    if(proc.rsx_state_reject()){const auto& j=*proc.rsx_state_reject();std::cout<<"NEXT RSX reject io="<<std::hex<<j.io<<" method="<<j.method<<" value="<<j.value<<std::dec<<"\n";}
}
int main(int argc,char** argv){
    CHECK(argc==8||argc==9||argc==10);
    {Lv2Process p;CHECK(!p.enable_rsx_indexed_flip_submission());CHECK(!p.enable_gcm_indexed_wait_flip_enqueue());CHECK(!p.enable_rsx_indexed_flip_completion_model());CHECK(!p.enable_rsx_indexed_wait_acquire_prefix());CHECK(!p.enable_rsx_indexed_second_draw());CHECK(!p.enable_gcm_indexed_second_flip_enqueue());CHECK(!p.enable_rsx_indexed_second_flip_submission());CHECK(!p.enable_gcm_indexed_second_wait_flip_enqueue());}
    auto b=read(argv[1]);auto fifo=read(argv[2]);auto expected=read(argv[4]);auto depth=read(argv[5]);sphere_fp=read(argv[6]);torus_fp=read(argv[7]);
    CHECK(expected.size()==W*H*3&&depth.size()==W*H*4&&sphere_fp.size()==640&&torus_fp.size()==640);
    constexpr std::array<std::string_view,30> modes{"valid","flip-gate-off","flip-bad-depth","flip-bad-blend","flip-bad-header","flip-wrong-id","flip-truncated","flip-late-tail","flip-label-stale","flip-current-stale","wait-valid","wait-bad-context","wait-high-context","wait-bad-callback","wait-stale-current","wait-stale-owner-label","wait-stale-flip-id","wait-stale-get","wait-short-range","completion-valid","completion-event-controls","completion-gate-off","completion-no-event","completion-acquire-gate-off","completion-bad-header","completion-bad-offset","completion-bad-value","completion-stale-slot","completion-stale-owner-label","completion-truncated"};
    constexpr std::array<std::string_view,8> fourth_modes{"wait-fourth-valid","wait-fourth-no-completion","wait-fourth-gate-off","wait-fourth-bad-target","wait-fourth-late-label","wait-fourth-bad-acquire","wait-fourth-render-refused","wait-fourth-font-refused"};
    if(argc==10){const std::filesystem::path ref=argv[9];second_sphere_fp=read(ref/"frame2-sphere-fp.bin");second_torus_fp=read(ref/"frame2-donut-fp.bin");second_rgb=read(ref/"frame2.rgb.bin");second_depth=read(ref/"frame2.depth.bin");
        CHECK(second_sphere_fp.size()==640&&second_torus_fp.size()==640&&second_rgb.size()==W*H*3&&second_depth.size()==W*H*4);
        mode=argv[8];if(mode=="fourth-all"){for(auto m0:fourth_modes){mode=m0;run_original(b,argv[3],fifo,expected,depth);}}
        else{CHECK(std::find(fourth_modes.begin(),fourth_modes.end(),mode)!=fourth_modes.end()||mode=="wait-fourth-enqueue-valid"||mode=="wait-fourth-enqueue-gate-off"||mode=="wait-fourth-enqueue-stale-label"||mode=="wait-fourth-enqueue-wrong-id"||mode=="wait-fourth-put2-valid"||mode=="wait-fourth-put2-gate-off"||mode=="wait-fourth-put2-wrong-id"||mode=="wait-fourth-put2-label-stale"||mode=="wait-fourth-wait2-valid"||mode=="wait-fourth-wait2-gate-off"||mode=="wait-fourth-wait2-bad-context"||mode=="wait-fourth-wait2-label-stale"||mode=="wait-fourth-wait2-history-stale");run_original(b,argv[3],fifo,expected,depth);}
    }else if(argc==9){mode=argv[8];CHECK(std::find(modes.begin(),modes.end(),mode)!=modes.end());run_original(b,argv[3],fifo,expected,depth);}
    else for(auto m0:modes){mode=m0;run_original(b,argv[3],fifo,expected,depth);}
    std::cout<<"original-indexed-pending-flip checks="<<checks<<"; explicit uncalibrated ideal render and synchronous label, no physical frame/flip claim\n";
}
