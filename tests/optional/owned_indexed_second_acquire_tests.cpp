#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/sha256.hpp"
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
std::vector<std::uint8_t> sphere_fp,torus_fp,second_sphere_fp,second_torus_fp;
std::string_view mode;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<mode<<":"<<__LINE__<<": " #x "\n";std::abort();}}while(false)
constexpr unsigned W=1280,H=720;
constexpr std::uint64_t put=Memory::rsx_context_base+0x40;
std::vector<std::uint8_t> read(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);CHECK(f);return {std::istreambuf_iterator<char>(f),{}};}
bool renderer(const RsxIndexedDraw& in,std::span<std::uint8_t> c,std::span<std::uint8_t> z,RsxIndexedRenderOutcome& out) noexcept {
    ++calls;
    {CHECK(in.indexed.reference_init);const auto& q=*in.indexed.reference_init;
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
    return true;
}
constexpr std::uint64_t A=Memory::rsx_local_base+0xf57afc0ull,B=Memory::rsx_local_base+0xf1f6f80ull,Z=Memory::rsx_local_base+0xee72f40ull;
constexpr auto labels_base=0x60300000u,context=0x60000000u,io_base=0x20100000u;
std::vector<std::uint8_t> snapshot(const Memory& m,std::uint64_t addr,std::size_t n){
    CHECK(m.data_prefix(addr,n,false)==n);CHECK(n%8u==0);
    std::vector<std::uint8_t> b(n);
    for(std::size_t i=0;i<n;i+=8){auto q=m.read(addr+i,8);for(unsigned j=0;j<8;++j)b[i+j]=static_cast<std::uint8_t>(q>>(56-8*j));}
    return b;
}
std::vector<std::uint8_t> fifo_snapshot(const Memory& m,std::uint32_t start,std::size_t n){
    CHECK(n%4u==0&&m.covers(std::uint64_t(io_base)+start,n));std::vector<std::uint8_t> b(n);
    for(std::size_t i=0;i<n;i+=4){const auto off=start+static_cast<std::uint32_t>(i);const auto raw=m.read_rsx_io_word(off);CHECK(raw&&m.rsx_io_offset(std::uint64_t(io_base)+off)==off&&m.read(std::uint64_t(io_base)+off,4)==*raw);for(unsigned j=0;j<4;++j)b[i+j]=static_cast<std::uint8_t>(*raw>>(24-8*j));}
    return b;
}
std::vector<std::uint8_t> rgb(const std::vector<std::uint8_t>& x){
    CHECK(x.size()==W*H*4u);std::vector<std::uint8_t> r(W*H*3u);
    for(std::size_t i=0;i<W*H;++i)for(unsigned j=0;j<3;++j)r[i*3+j]=x[i*4+1+j];
    return r;
}
std::vector<std::uint8_t> pinned(const std::filesystem::path& dir,const char* name,const char* sha){auto b=read(dir/name);CHECK(sha256_hex(b)==sha);return b;}
bool same_flip(const RsxIndexedPendingFlip& x,const RsxIndexedPendingFlip& y){return x.context_id==y.context_id&&x.input_get==y.input_get&&x.flip_io==y.flip_io&&x.guest_put==y.guest_put&&x.guest_get==y.guest_get&&x.guest_ref==y.guest_ref&&x.selected.id==y.selected.id&&x.selected.descriptor==y.selected.descriptor&&x.backend_index==y.backend_index&&x.backend_value==y.backend_value&&x.uncalibrated_render==y.uncalibrated_render&&x.uncalibrated_reference_init==y.uncalibrated_reference_init&&x.uncalibrated_dither_quantization==y.uncalibrated_dither_quantization;}
bool same_completion(const RsxIndexedFlipCompletion& x,const RsxIndexedFlipCompletion& y){return same_flip(x.submission,y.submission)&&x.wait_ea==y.wait_ea&&x.previous_slot==y.previous_slot&&x.logical_only==y.logical_only;}
bool same_acquire(const RsxIndexedWaitAcquireWitness& x,const RsxIndexedWaitAcquireWitness& y){return x.context_id==y.context_id&&x.input_get==y.input_get&&x.output_get==y.output_get&&x.guest_put==y.guest_put&&x.guest_ref==y.guest_ref&&x.buffer_id==y.buffer_id;}
bool same_draw(const RsxIndexedBackendLabelWitness& x,const RsxIndexedBackendLabelWitness& y){return x.context_id==y.context_id&&x.input_get==y.input_get&&x.tail_io==y.tail_io&&x.output_get==y.output_get&&x.invalidations==y.invalidations&&x.release.index==y.release.index&&x.release.encoded==y.release.encoded&&x.release.before==y.release.before&&x.release.value==y.release.value;}
void run(const std::vector<std::uint8_t>& b,const std::vector<std::uint8_t>& r0,const std::vector<std::uint8_t>& z0,const std::vector<std::uint8_t>& r1,const std::vector<std::uint8_t>& z1){
    Memory m(1u<<25);auto e=load_elf(b,m,{.cell_thread=true,.cell_sparse_image=true});if(!e)std::cerr<<e.error<<'\n';CHECK(e&&e.tls);
    CHECK(m.enable_large_user_arena()&&m.enable_large_mmapper_quota()&&m.enable_second_mmapper_rsx_io());
    Lv2Process proc(e.tls);Ppu p;
    CHECK(proc.enable_rsx_clear_state());CHECK(proc.enable_sparse_spinlock_initialize());CHECK(proc.enable_mmapper_address_reservation());CHECK(proc.enable_sparse_spinlock_lock());CHECK(proc.enable_sparse_spinlock_unlock());CHECK(proc.enable_mmapper_memory_object());CHECK(proc.enable_mmapper_search_map());CHECK(proc.enable_mapped_lwmutex_create());CHECK(proc.enable_mapped_lwmutex_lock());CHECK(proc.enable_initial_tls_lwmutex_create());
    CHECK(proc.enable_rsxtimestamp_ram_output()&&proc.enable_initial_tls_second_lwmutex_create()&&proc.enable_initial_tls_third_lwmutex_create()&&proc.enable_mapped_lwmutex_recursive_lock()&&proc.enable_mapped_lwmutex_recursive_unlock()&&proc.enable_mapped_lwmutex_final_unlock()&&proc.enable_initial_tls_second_lwmutex_lock()&&proc.enable_initial_tls_owned_lwmutex_operations()&&proc.enable_rsxtimestamp_mapped_tty_capture()&&proc.enable_rsxtimestamp_mapped_ramfs_append()&&proc.enable_rsxtimestamp_disconnected_pad_io()&&proc.enable_rsxtimestamp_disconnected_pad_info()&&proc.enable_extended_mmapper_allocation()&&proc.enable_second_mmapper_search_map()&&proc.enable_second_mmapper_gcm_io()&&proc.enable_gcm_label_address());
    CHECK(proc.enable_rsx_idle_barrier_model(255)&&proc.enable_rsx_shade_model_metadata());CHECK(proc.enable_rsx_front_face_metadata());CHECK(proc.enable_rsx_xrgb_descriptor_metadata());CHECK(proc.enable_rsx_texture_cache_metadata());CHECK(proc.enable_rsx_texture_descriptor_metadata());CHECK(proc.enable_generic_xrgb_preserve_clear());CHECK(proc.enable_rsx_depth_control_metadata());CHECK(proc.enable_rsx_viewport_clip_metadata());CHECK(proc.enable_rsx_inline_literal_transfer());CHECK(proc.enable_rsx_fragment_bind64_metadata());CHECK(proc.enable_rsx_indexed_metadata());CHECK(proc.enable_rsx_indexed_renderer(renderer,2));CHECK(proc.enable_rsx_font_metadata());CHECK(proc.enable_rsx_font_renderer(font_renderer));CHECK(proc.enable_rsx_reference_init_ideal_rne());CHECK(proc.enable_gcm_sdk_flip_enqueue());CHECK(proc.enable_rsx_indexed_backend_label_model(254));CHECK(proc.enable_rsx_indexed_flip_submission());CHECK(proc.enable_gcm_indexed_wait_flip_enqueue());CHECK(proc.enable_rsx_indexed_flip_completion_model());CHECK(proc.enable_rsx_indexed_second_draw());CHECK(proc.enable_gcm_indexed_second_flip_enqueue());CHECK(proc.enable_rsx_indexed_second_flip_submission());CHECK(proc.enable_gcm_indexed_second_wait_flip_enqueue());
    CHECK(proc.enable_rsx_indexed_second_completion());CHECK(!proc.enable_rsx_indexed_second_completion());
    if(mode!="prefix-gate-off"){CHECK(proc.enable_rsx_indexed_second_wait_acquire_prefix());CHECK(!proc.enable_rsx_indexed_second_wait_acquire_prefix());}
    const auto error=proc.imports().bind(b,m,true);if(!error.empty())std::cerr<<error<<'\n';CHECK(error.empty());
    p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[12]=0x100000;CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;CHECK(proc.prepare_sparse_main_tls(p,m,e));
    unsigned last_pubs=0;std::uint64_t retired=0;bool first_event=false,second_event=false;
    std::vector<std::uint8_t> archived_a;
    for(unsigned i=0;i<2000000;++i){
        const auto* imp=proc.imports().at_trap(p.pc);std::uint32_t op=0;
        if(!imp&&m.fetch32(p.pc,op)&&op==0x44000002u)std::cout<<"owned actual raw syscall "<<p.gpr[11]<<" r3="<<std::hex<<p.gpr[3]<<" r4="<<p.gpr[4]<<std::dec<<" retired="<<retired<<"\n";
        if(imp)std::cout<<"owned actual import "<<imp->library<<":"<<std::hex<<imp->nid<<" pc="<<p.pc<<" r3="<<p.gpr[3]<<" r4="<<p.gpr[4]<<std::dec<<" retired="<<retired<<"\n";
        auto r=proc.run(p,m,1);retired+=r.cpu.retired;
        if(r.cpu.reason!=Stop::budget){std::cerr<<"unexpected stop="<<name(r.cpu.reason)<<" pc="<<std::hex<<r.cpu.pc<<" opcode="<<r.cpu.opcode<<" detail="<<r.cpu.detail<<" r3="<<p.gpr[3]<<std::dec<<" retired="<<retired<<" imports="<<proc.import_calls()<<"\n";
            if(proc.rsx_state_reject()){const auto j=*proc.rsx_state_reject();std::cerr<<"reject io="<<std::hex<<j.io<<" method="<<j.method<<" value="<<j.value<<std::dec<<"\n";}
            CHECK(false);}
        if(proc.rsx_fifo_stats().publishes!=last_pubs){++last_pubs;CHECK(proc.rsx_fifo_stats().publishes==last_pubs);std::cout<<"owned true PUT #"<<last_pubs<<" retired="<<retired<<" GET="<<std::hex<<m.read(put+4,4)<<" PUT="<<m.read(put,4)<<std::dec<<" callbacks="<<calls<<"+"<<font_calls<<"\n";
            CHECK(m.read(put,4)==m.read(put+4,4)&&m.read(put+8,4)==UINT32_MAX);
            if(last_pubs==1){CHECK(proc.mmapper_address_reservation()&&proc.mmapper_memory_object()&&proc.second_mmapper_object()&&m.mmapper_mapped()&&m.second_mmapper_map_base()==io_base&&m.second_mmapper_backing_size()==0x100000u&&proc.gcm_first_segment()->io==io_base&&proc.gcm_first_segment()->io_bytes==0x100000u);std::cout<<"owned actual mmapper 1MiB second physical backing and IO map committed\n";}
            if(last_pubs==2){archived_a=snapshot(m,A,W*H*4u);CHECK(rgb(archived_a)==r0&&snapshot(m,Z,W*H*4u)==z0);const auto& release=proc.rsx_indexed_backend_label_model()->committed->release;CHECK(release.index==254u&&release.before==0u&&release.value==1u&&m.read(labels_base+0xfe0,4)==1u);std::cout<<"owned first exact independent RGB/Z 921600 pixels; backend label254 "<<std::hex<<release.before<<"->"<<release.value<<std::dec<<"\n";}
            if(last_pubs==4){CHECK(snapshot(m,A,W*H*4u)==archived_a&&rgb(snapshot(m,B,W*H*4u))==r1&&snapshot(m,Z,W*H*4u)==z1);CHECK(proc.rsx_indexed_second_draw()->release.before==1u&&proc.rsx_indexed_second_draw()->release.value==2u);std::cout<<"owned second exact independent RGB/Z 921600 pixels; preserved A0, backend label254 1->2\n";}
        }
        if(proc.gcm_indexed_wait_flip_ea()&&!first_event){
            CHECK(last_pubs==3&&proc.rsx_indexed_pending_flip());const auto f=*proc.rsx_indexed_pending_flip();CHECK(f.selected.id==0&&f.guest_get==0x1d04u);
            CHECK(proc.deliver_rsx_indexed_completion(p,m,f.context_id,0,f.flip_io));first_event=true;
            CHECK(proc.rsx_indexed_flip_completion_model()->completed&&m.read(labels_base+0x10,4)==0);
            std::cout<<"owned first explicit event accepted after actual wait, no further CPU step\n";
        }
        if(proc.gcm_indexed_second_wait_flip_ea()){
            CHECK(first_event&&last_pubs==5&&proc.rsx_indexed_pending_flip());const auto f=*proc.rsx_indexed_pending_flip();
            CHECK(f.selected.id==1&&f.guest_get==0x2940u&&f.backend_value==2u&&proc.rsx_indexed_flip_completion_model()->acquired&&calls==4&&font_calls==2);
            const auto prior=*proc.rsx_indexed_flip_completion_model();const auto prior_draw=*proc.rsx_indexed_second_draw();const auto oldg=p.gpr,oldf=p.fpr;const auto oldv=p.vr;const auto oldpc=p.pc,oldlr=p.lr,oldctr=p.ctr,clock=proc.clock_us();const auto oldcr=p.cr,oldxer=p.xer,oldfpscr=p.fpscr,oldvscr=p.vscr;
            const auto a=snapshot(m,A-16,W*H*4u+32),bb=snapshot(m,B-16,W*H*4u+32),z=snapshot(m,Z-16,W*H*4u+32),labels=snapshot(m,labels_base,4096);const auto queued=fifo_snapshot(m,0x1000,0x1950);const auto control=snapshot(m,put,16);const auto gcm=snapshot(m,context,16);
            const auto unchanged=[&](){CHECK(snapshot(m,A-16,W*H*4u+32)==a&&snapshot(m,B-16,W*H*4u+32)==bb&&snapshot(m,Z-16,W*H*4u+32)==z&&snapshot(m,labels_base,4096)==labels&&fifo_snapshot(m,0x1000,0x1950)==queued&&snapshot(m,put,16)==control&&snapshot(m,context,16)==gcm);CHECK(p.gpr==oldg&&p.fpr==oldf&&p.vr==oldv&&p.pc==oldpc&&p.lr==oldlr&&p.ctr==oldctr&&p.cr==oldcr&&p.xer==oldxer&&p.fpscr==oldfpscr&&p.vscr==oldvscr&&proc.clock_us()==clock);CHECK(proc.rsx_fifo_stats().publishes==5&&proc.rsx_indexed_pending_flip()&&same_flip(*proc.rsx_indexed_pending_flip(),f)&&proc.rsx_indexed_second_draw()&&same_draw(*proc.rsx_indexed_second_draw(),prior_draw)&&proc.rsx_indexed_flip_completion_model()->completed&&same_completion(*proc.rsx_indexed_flip_completion_model()->completed,*prior.completed)&&proc.rsx_indexed_flip_completion_model()->acquired&&same_acquire(*proc.rsx_indexed_flip_completion_model()->acquired,*prior.acquired));};
            CHECK(!proc.deliver_rsx_indexed_second_completion(p,m,f.context_id,0,f.flip_io));unchanged();
            if(mode!="no-event"){
                CHECK(proc.deliver_rsx_indexed_second_completion(p,m,f.context_id,1,f.flip_io));unchanged();
                CHECK(!proc.deliver_rsx_indexed_second_completion(p,m,f.context_id,1,f.flip_io));unchanged();
                CHECK(proc.rsx_indexed_second_completion()&&proc.rsx_indexed_second_completion()->logical_only&&same_flip(proc.rsx_indexed_second_completion()->submission,f)&&proc.rsx_indexed_second_completion()->previous_slot[0]==0&&proc.flip_waiting()->done);
                std::cout<<"owned second explicit event accepted; duplicate/wrong id refused, slot and full guarded attachments/controls/FIFO/CPU/clock unchanged\n";
            }else{
                unchanged();CHECK(!proc.rsx_indexed_second_completion()&&!proc.flip_waiting()->done);
                std::cout<<"owned explicit second event omitted; equality already zero is not sufficient\n";
            }
            // The owned guest now copies the genuine pinned sixth suffix,
            // not the SDK-owned first three wait words, and executes STW.
            const auto prior_event=proc.rsx_indexed_second_completion();
            CHECK(!proc.rsx_indexed_second_acquire());
            bool seen_put=false;
            for(unsigned k=0;k<20000u;++k){
                std::uint32_t opcode=0;
                if(m.fetch32(p.pc,opcode)&&opcode==0x92550000u&&p.gpr[21]==put){seen_put=true;break;}
                auto step=proc.run(p,m,1);retired+=step.cpu.retired;CHECK(step.cpu.reason==Stop::budget);
            }
            CHECK(seen_put&&p.gpr[18]==0x3564u&&m.read(context+8,4)==io_base+0x3564u&&m.read(put,4)==0x2940u&&m.read(put+4,4)==0x2940u);
            auto raw=fifo_snapshot(m,0x2940u,3108u);
            CHECK(sha256_hex(raw)=="56e001f896bb5bd0d8f4a839e42b85efc92c5563ac63a3c905cdefd8de07270c");
            CHECK(snapshot(m,A-16,W*H*4u+32)==a&&snapshot(m,B-16,W*H*4u+32)==bb&&snapshot(m,Z-16,W*H*4u+32)==z&&snapshot(m,labels_base,4096)==labels);
            const auto change=[&](std::uint32_t io,std::uint32_t value){m.write(std::uint64_t(io_base)+io,4,value);};
            if(mode=="bad-header")change(0x2940u,0x40064u);
            if(mode=="bad-slot")change(0x2944u,0x20u);
            if(mode=="bad-value")change(0x2948u,1u);
            if(mode=="bad-suffix")change(0x294cu,0u);
            if(mode=="stale-history")change(0x1d0cu,1u);
            if(mode=="stale-label")m.write(labels_base+0xfe0u,4,1u);
            if(mode=="stale-slot")m.write(labels_base+0x10u,4,0x1337c0d3u);
            if(mode=="truncated")p.gpr[18]=0x2948u;
            const auto pre_fifo=fifo_snapshot(m,0x1000u,0x2568u),pre_labels=snapshot(m,labels_base,4096),pre_gcm=snapshot(m,context,16),pre_ctrl=snapshot(m,put,16);
            // Every previously witnessed shader, geometry, texture and font
            // span plus adjacent guards must remain byte-identical across
            // the actual prefix/refusal; the unsupported suffix is inert.
            constexpr std::array<std::pair<std::uint64_t,std::size_t>,11> source_spans{{
                {0xcee49300u,1058u*48u},{0xcee46280u,12288u},{0xcee39600u,1089u*48u},{0xcee36580u,12288u},
                {0xcee72c80u,640u},{0xcee62c00u,65536u},{0xcee62b80u,80u},{0xcee5eb00u,16384u},
                {0xcee5ba80u,192u},{0xcee59a00u,128u},{0xcee55980u,256u}}};
            std::array<std::vector<std::uint8_t>,source_spans.size()> source_before;
            for(std::size_t span_id=0;span_id<source_spans.size();++span_id)source_before[span_id]=snapshot(m,source_spans[span_id].first-16u,source_spans[span_id].second+32u);

            const auto pre_gpr=p.gpr,pre_fpr=p.fpr;const auto pre_vr=p.vr;const auto pre_cr=p.cr,pre_xer=p.xer,pre_fpscr=p.fpscr,pre_vscr=p.vscr;
            const auto real_put=p.gpr[18],pc=p.pc,pre_retired=retired,pre_imports=proc.import_calls();
            auto terminal=proc.run(p,m,1);retired+=terminal.cpu.retired;
            const bool admitted=mode=="prefix-valid";
            const auto expected_get=admitted?0x294cu:0x2940u;
            CHECK(terminal.cpu.reason==Stop::model_limit&&terminal.cpu.retired==1&&terminal.cpu.pc==pc&&terminal.cpu.opcode==0x92550000u&&retired==pre_retired+1u&&proc.import_calls()==pre_imports);
            CHECK(m.read(put,4)==real_put&&m.read(put+4,4)==expected_get&&m.read(put+8,4)==UINT32_MAX);
            CHECK(proc.rsx_fifo_stats().publishes==5&&last_pubs==5&&calls==4&&font_calls==2&&proc.clock_us()==clock);
            CHECK(snapshot(m,A-16,W*H*4u+32)==a&&snapshot(m,B-16,W*H*4u+32)==bb&&snapshot(m,Z-16,W*H*4u+32)==z);
            CHECK(pre_fifo==fifo_snapshot(m,0x1000u,0x2568u)&&pre_labels==snapshot(m,labels_base,4096)&&pre_gcm==snapshot(m,context,16));
            for(std::size_t span_id=0;span_id<source_spans.size();++span_id)CHECK(snapshot(m,source_spans[span_id].first-16u,source_spans[span_id].second+32u)==source_before[span_id]);
            auto expected_ctrl=pre_ctrl;
            for(unsigned j=0;j<4;++j){expected_ctrl[j]=static_cast<std::uint8_t>(real_put>>(24-8*j));expected_ctrl[4+j]=static_cast<std::uint8_t>(expected_get>>(24-8*j));}
            CHECK(snapshot(m,put,16)==expected_ctrl);
            CHECK(p.gpr==pre_gpr&&p.fpr==pre_fpr&&p.vr==pre_vr&&p.cr==pre_cr&&p.xer==pre_xer&&p.fpscr==pre_fpscr&&p.vscr==pre_vscr);
            CHECK(proc.rsx_indexed_flip_completion_model()->completed&&same_completion(*proc.rsx_indexed_flip_completion_model()->completed,*prior.completed)&&proc.rsx_indexed_flip_completion_model()->acquired&&same_acquire(*proc.rsx_indexed_flip_completion_model()->acquired,*prior.acquired));
            CHECK(proc.rsx_indexed_second_draw()&&same_draw(*proc.rsx_indexed_second_draw(),prior_draw));
            CHECK(proc.rsx_indexed_second_completion().has_value()==prior_event.has_value()&&(!prior_event||same_completion(*proc.rsx_indexed_second_completion(),*prior_event)));
            CHECK(proc.flip_waiting()->done==(mode!="no-event")&&proc.flip_waiting()->completed_queries==1u&&proc.flip_waiting()->resets==2u);
            CHECK(proc.rsx_indexed_second_acquire().has_value()==admitted&&proc.rsx_indexed_pending_flip().has_value()==!admitted);
            CHECK(proc.rsx_state_reject()&&proc.rsx_state_reject()->io==(admitted?0x294cu:0x2940u));
            if(admitted){const auto& acq=*proc.rsx_indexed_second_acquire();CHECK(acq.context_id==f.context_id&&acq.buffer_id==1u&&acq.input_get==0x2940u&&acq.output_get==0x294cu&&acq.guest_put==0x3564u&&acq.guest_ref==UINT32_MAX);CHECK(proc.rsx_state_reject()->method==0x194u&&proc.rsx_state_reject()->value==0xfeed0000u);}
            else CHECK(same_flip(*proc.rsx_indexed_pending_flip(),f));
            const auto stopped=proc.run(p,m,1);CHECK(stopped.cpu.reason==Stop::model_limit&&stopped.cpu.retired==0&&m.read(put+4,4)==expected_get&&proc.rsx_fifo_stats().publishes==5u);
            CHECK(!proc.deliver_rsx_indexed_second_completion(p,m,f.context_id,1,f.flip_io));
            std::cout<<"owned sixth actual STW "<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" PUT="<<std::hex<<real_put<<" GET="<<expected_get<<" reject="<<proc.rsx_state_reject()->io<<" method="<<proc.rsx_state_reject()->method<<" value="<<proc.rsx_state_reject()->value<<std::dec<<" second_prefix="<<admitted<<"; no sixth completed publication or new draw\n";
            second_event=true;break;
        }
    }
    CHECK(second_event&&last_pubs==5&&first_event);
    std::cout<<"PASS authored witness-input second-acquire diagnostic mode="<<mode<<" retired="<<retired<<" imports="<<proc.import_calls()<<" PUTs="<<last_pubs<<" draws="<<calls<<"+"<<font_calls<<" checks="<<checks<<"; independent RGB/depth match, no external guest ELF, no physical timing, no game claim\n";
}
int main(int argc,char** argv){CHECK(argc==4);mode=argv[3];CHECK(mode=="prefix-valid"||mode=="prefix-gate-off"||mode=="no-event"||mode=="bad-header"||mode=="bad-slot"||mode=="bad-value"||mode=="bad-suffix"||mode=="stale-history"||mode=="stale-label"||mode=="stale-slot"||mode=="truncated");const std::filesystem::path refs=argv[2];auto b=read(argv[1]);CHECK(sha256_hex(b)=="fbb6c1197976f303458ed0a711f61a391b5e748ec1cc2d5b18c82b38f6c4eeec");sphere_fp=pinned(refs,"sphere-fp.bin","1716933593de23c305a04d27399ccf42c75f338add56bca91c7428fcf973d8c2");torus_fp=pinned(refs,"donut-fp.bin","692e051ef3b6b3b4ec3737c56e64fa4946134078f51dfc7d9a16ebe239ece015");second_sphere_fp=pinned(refs,"frame2-sphere-fp.bin","c3c15994a4ef9445464d3520f52f31f5b8328d086490861b0a6465891df44cb4");second_torus_fp=pinned(refs,"frame2-donut-fp.bin","ed03cf99a4a1eb21e255b613485eaa4e16d6e38043f98af3e43c3b803914521d");auto r0=pinned(refs,"ideal.rgb.bin","488c99f6121c280e23b0977938b5d297850a808f633e4442130d571b14a130fb"),z0=pinned(refs,"separate.depth.bin","7fd5de99c0d38e4cf4af06231e241b201b6c63ec56dabc4115f7561f08a2f806"),r1=pinned(refs,"frame2.rgb.bin","a0afff591c10126cd8cdb70d2481e9159e6326f2b94fc17d0c648901b4e374b0"),z1=pinned(refs,"frame2.depth.bin","db9ce2542617e47ad30c31a2fdc983cfd9b423f45002aef9807d7c2585300a1f");run(b,r0,z0,r1,z1);}
