#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/rsx_points_cpu.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string_view>
using namespace cellseed;
using U=std::uint64_t;
U checks=0;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
constexpr U words=1280u*720u;
constexpr std::uint32_t clear_a=0x40404040u,clear_z=0xffffff00u;
constexpr std::array<unsigned,14> lit_counts{100,184,2269,3443,17267,49523,78283,110539,131275,156155,181219,181225,181881,182663};
constexpr std::array<std::uint32_t,14> begins{0x1220,0x1260,0x1298,0x12d0,0x1300,0x1328,0x1350,0x1378,0x13a0,0x13d0,0x1408,0x1440,0x1470,0x152c};
constexpr std::array<std::uint32_t,14> ends{0x1238,0x1278,0x12b0,0x12e8,0x1318,0x1340,0x1368,0x1390,0x13b8,0x13e8,0x1420,0x1458,0x1488,0x1544};
constexpr std::array<std::uint32_t,14> modes{1,2,4,3,5,6,7,9,8,10,10,10,10,10};
constexpr std::array<RsxPointRenderer,10> exact_callbacks{render_rsx_points,render_rsx_stippled_horizontal_lines,
    render_rsx_wide_line_strip,render_rsx_smooth_line_loop,render_rsx_triangle_list,render_rsx_triangle_strip,
    render_rsx_triangle_fan,render_rsx_quad_strip,render_rsx_quads,render_rsx_polygon_fill};
constexpr std::array<RsxPointRenderer,4> experimental_callbacks{render_rsx_polygon_smooth_experimental,
    render_rsx_polygon_points,render_rsx_polygon_line,render_rsx_polygon_stipple};
struct OraclePixel {std::uint32_t color=clear_a;std::uint8_t first=255;};
std::vector<OraclePixel> oracle(static_cast<std::size_t>(words));
std::vector<std::uint8_t> read_file(const char* path){
    std::ifstream in(path,std::ios::binary);CHECK(in);return {std::istreambuf_iterator<char>(in),{}};
}
std::uint32_t first_two_oracle(unsigned x,unsigned y,unsigned scopes){
    if((y>=663&&y<=667)||(y>=555&&y<=559)){
        const bool upper=y>=663;
        if(x>=61&&x<=65)return upper?0x0000ff00u:0x00ff0000u;
        if(x>=189&&x<=193)return upper?0x000000ffu:0u;
    }
    if(scopes>=2 && (y==665||y==557) && x>=256&&x<384){
        const unsigned j=x-256;
        constexpr bool stipple[16]={false,false,true,false,true,true,false,false,false,true,false,false,true,false,false,false};
        if(stipple[(j/3)%16]){
            const auto t=255u*(2*j+1),b=(t+128u)/256u,a=255u-b;
            return y==665?(a<<8)|b:a<<16;
        }
    }
    return clear_a;
}
void merge(unsigned ordinal,std::span<const std::uint8_t> rgba,std::span<const std::uint8_t> be_depth={}){
    CHECK(ordinal>=2 && ordinal<14 && rgba.size()==words*4 && (be_depth.empty()||be_depth.size()==words*4));
    unsigned writes=0;
    for(std::size_t i=0;i<oracle.size();++i){
        const auto k=i*4;
        const auto a=(std::uint32_t(rgba[k+3])<<24)|(std::uint32_t(rgba[k])<<16)|(std::uint32_t(rgba[k+1])<<8)|rgba[k+2];
        const bool drawn=a!=clear_a;
        if(!be_depth.empty()){
            const auto z=(std::uint32_t(be_depth[k])<<24)|(std::uint32_t(be_depth[k+1])<<16)|(std::uint32_t(be_depth[k+2])<<8)|be_depth[k+3];
            CHECK(z==(drawn?0u:clear_z));
        }
        if(drawn){
            ++writes;
            // Every actual isolated original foreground is disjoint from
            // earlier scopes. Verify this, don't merely add draw counts.
            CHECK(oracle[i].first==255);
            oracle[i]={a,static_cast<std::uint8_t>(ordinal)};
        }
    }
    CHECK(writes==lit_counts[ordinal]-lit_counts[ordinal-1]);
}
void prepare_oracle(char** argv){
    unsigned first=0,second=0;
    for(unsigned y=0;y<720;++y)for(unsigned x=0;x<1280;++x){
        const auto p=first_two_oracle(x,y,1),q=first_two_oracle(x,y,2);
        if(p!=clear_a){CHECK(q==p);oracle[y*1280u+x]={p,0};++first;}
        else if(q!=clear_a){oracle[y*1280u+x]={q,1};++second;}
    }
    CHECK(first==100 && second==84);
    for(unsigned scope=2;scope<10;++scope)merge(scope,read_file(argv[scope]));
    const auto smooth=read_file(argv[10]),depth=read_file(argv[11]);
    merge(10,smooth,depth); // independent rational ideal area-integral oracle, not physical PS3
    for(unsigned scope=11;scope<14;++scope)merge(scope,read_file(argv[scope+1]));
}
void check_quality(const RsxDrawPrefixState& q,unsigned n,bool experimental,bool second=false){
    CHECK(q.display_buffer_index==unsigned(second));
    const auto delta=second?0x564u:0u;
    CHECK(q.committed==n && q.verified_prefix_draws==std::min(n,10u));
    CHECK(q.reference_mode==(experimental?RsxPrefixMode::experimental_ideal_smooth:RsxPrefixMode::exact_only));
    const bool taint=n>10;
    CHECK(q.uncalibrated_draw_mask==(taint?0x400u:0u));
    CHECK(q.surface_quality==(taint?RsxDrawQuality::uncalibrated_ideal_smooth:n?RsxDrawQuality::verified_host_reference:RsxDrawQuality::uncommitted));
    CHECK(q.experimental_model==(taint?RsxExperimentalModel::ideal_area_integral_smooth_polygon_v1:RsxExperimentalModel::none));
    CHECK(q.first_uncalibrated_ordinal==(taint?std::optional<std::uint32_t>{10}:std::nullopt));
    CHECK(q.first_uncalibrated_begin_io==(taint?std::optional<std::uint32_t>{0x1408u+delta}:std::nullopt));
    for(unsigned i=0;i<14;++i){
        if(i<n){CHECK(q.begin[i]==begins[i]+delta && q.end[i]==ends[i]+delta && q.mode[i]==modes[i]);
            CHECK(q.scope_quality[i]==(i==10?RsxDrawQuality::uncalibrated_ideal_smooth:RsxDrawQuality::verified_host_reference));}
        else{CHECK(q.begin[i]==0 && q.end[i]==0 && q.mode[i]==0 && q.scope_quality[i]==RsxDrawQuality::uncommitted);}
    }
}
unsigned exact_memory(const Memory& m,unsigned n){
    constexpr U a=0xc0000000,z=0xc0708000;
    unsigned lit=0;
    for(U i=0;i<words;++i){
        const auto pixel=oracle[static_cast<std::size_t>(i)];const bool drawn=pixel.first<n;
        CHECK(m.read(a+i*4,4)==(drawn?pixel.color:clear_a));
        CHECK(m.read(z+i*4,4)==(drawn?0u:clear_z));lit+=drawn;
    }
    CHECK(lit==lit_counts[n-1]);return lit;
}
bool refuse_smooth(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==84 && d.count==6 && render_rsx_polygon_smooth_experimental(d,a,z));a[0]^=255;z[0]^=255;return false;
}
bool refuse_points(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==90 && d.count==6 && render_rsx_polygon_points(d,a,z));a[0]^=255;return false;
}
bool refuse_line(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==96 && d.count==6 && render_rsx_polygon_line(d,a,z));z[0]^=255;return false;
}
bool refuse_stipple(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==102 && d.count==6 && render_rsx_polygon_stipple(d,a,z));a[0]^=255;return false;
}
struct Change{U at=0;std::uint32_t before=0,after=0;};
struct Case {
    const char* name;
    unsigned offered,expected,refuse;
    bool accidental=false;
    std::array<Change,2> edits{};
    std::uint32_t reject_io=0,reject_method=0,reject_value=0;
};
bool enable_exact(Lv2Process& proc,const std::array<RsxPointRenderer,10>& x=exact_callbacks){
    return proc.enable_rsx_draw_prefix(x[0],x[1],x[2],x[3],x[4],x[5],x[6],x[7],x[8],x[9]);
}
void run(const std::vector<std::uint8_t>& b,const Case& c){
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);auto callbacks=experimental_callbacks;
    if(c.refuse){CHECK(c.refuse>=11 && c.refuse<=14);callbacks[c.refuse-11]=std::array<RsxPointRenderer,4>{refuse_smooth,refuse_points,refuse_line,refuse_stipple}[c.refuse-11];}
    if(c.offered==10){auto x=exact_callbacks;if(c.accidental)x[9]=experimental_callbacks[0];CHECK(enable_exact(proc,x));}
    else{CHECK(c.offered>=11 && c.offered<=14);for(unsigned i=c.offered-10;i<4;++i)callbacks[i]=nullptr;
        CHECK(proc.enable_rsx_experimental_smooth_prefix(exact_callbacks,{callbacks[0],callbacks[1],callbacks[2],callbacks[3]}));}
    const bool experimental=c.offered>10;
    check_quality(*proc.rsx_draw_prefix(),0,experimental);
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{"primitives.ppu.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    U total=0;unsigned seen=0;Lv2Result r{};bool edit_site=false;
    while(total<100000){
        if(p.pc==0x13dc0 && proc.gcm_first_segment() && m.read(0x60100040,4)==0x1000){
            CHECK(!edit_site && m.read(0x60100044,4)==0x1000);edit_site=true;
            // Negative observer-only edits occur after original guest construction
            // and before the original PUT. Positive runs edit nothing.
            for(const auto& edit:c.edits)if(edit.at){CHECK(m.read(edit.at,4)==edit.before);m.write(edit.at,4,edit.after);}
        }
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(proc.rsx_draw_prefix()->committed>seen){
            seen=proc.rsx_draw_prefix()->committed;CHECK(seen<=c.expected);
            check_quality(*proc.rsx_draw_prefix(),seen,experimental);
            CHECK(m.read(0x60100040,4)==0x1554 && m.read(0x60100044,4)==ends[seen-1] && m.read(0x60100048,4)==UINT32_MAX);
            const auto lit=exact_memory(m,seen);
            std::cout<<c.name<<" prefix="<<seen<<" lit="<<lit<<" verified_host_prefix="<<proc.rsx_draw_prefix()->verified_prefix_draws
                     <<" taint_mask=0x"<<std::hex<<proc.rsx_draw_prefix()->uncalibrated_draw_mask<<" GET=0x"<<ends[seen-1]<<std::dec<<"\n";
        }
        if(r.cpu.reason!=Stop::budget)break;
        CHECK(r.cpu.retired==1);
    }
    CHECK(edit_site && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject() && proc.import_calls()==43);
    CHECK(seen==c.expected && proc.rsx_point_bridge()->committed_draws==c.expected && proc.rsx_fifo_stats().publishes==c.expected);
    CHECK(total==18574u+(c.expected/2u));
    check_quality(*proc.rsx_draw_prefix(),seen,experimental);
    const auto lit=exact_memory(m,seen);
    CHECK(m.read(0x60100040,4)==0x1554 && m.read(0x60100044,4)==ends[seen-1] && m.read(0x60100048,4)==UINT32_MAX);
    CHECK(proc.flip_waiting()->status_known && !proc.flip_waiting()->done && !proc.headless_flip());
    CHECK(proc.flip_append() && proc.flip_append()->commands==1);
    CHECK(proc.rsx_clear_state()->clears==1 && proc.rsx_surface_state()->complete);
    const auto& primitive=*proc.rsx_primitive_state();
    if(seen==9)CHECK(!primitive.back_polygon_mode && !primitive.polygon_smooth && !primitive.polygon_stipple);
    if(seen==10)CHECK(primitive.back_polygon_mode==0x1b02 && !primitive.polygon_smooth && !primitive.polygon_stipple);
    if(seen==11)CHECK(primitive.back_polygon_mode==0x1b02 && primitive.polygon_smooth==1 && !primitive.polygon_stipple);
    if(seen==12)CHECK(primitive.back_polygon_mode==0x1b00 && primitive.polygon_smooth==0 && !primitive.polygon_stipple);
    if(seen==13)CHECK(primitive.back_polygon_mode==0x1b01 && primitive.polygon_smooth==0 && !primitive.polygon_stipple);
    if(seen==14){CHECK(primitive.back_polygon_mode==0x1b02 && primitive.polygon_smooth==0 && primitive.polygon_stipple==1 && primitive.polygon_stipple_pattern);for(unsigned i=0;i<32;++i)CHECK((*primitive.polygon_stipple_pattern)[i]==(1u<<i));}
    const auto& reject=*proc.rsx_state_reject();
    CHECK(reject.io==c.reject_io && reject.method==c.reject_method && reject.value==c.reject_value);
    const bool refused=c.refuse||c.accidental;
    CHECK(proc.rsx_point_bridge()->renderer_calls==seen+static_cast<unsigned>(refused));
    CHECK(proc.rsx_point_bridge()->renderer_refused==refused);
    // Host cannot reset or upgrade this already-enabled process's quality
    // by installing another profile or pretending to latch a flip.
    CHECK(!enable_exact(proc) && !proc.enable_headless_point_flip(render_rsx_points) && !proc.latch_headless_flip(m));
    check_quality(*proc.rsx_draw_prefix(),seen,experimental);CHECK(exact_memory(m,seen)==lit);
    std::cout<<c.name<<" stop retired="<<total<<" imports=43 committed="<<seen<<" lit="<<lit<<" reject_io=0x"<<std::hex<<reject.io
             <<" method=0x"<<reject.method<<" value=0x"<<reject.value<<" mask=0x"<<proc.rsx_draw_prefix()->uncalibrated_draw_mask<<std::dec
             <<" verified_host_prefix="<<proc.rsx_draw_prefix()->verified_prefix_draws<<" surface="<<(seen>10?"UNCALIBRATED_IDEAL_MODEL":"VERIFIED_HOST_REFERENCE")<<" no flip/frame\n";
}
// Separate opt-in experimental headless test. It exercises the original
// guest's actual published flip and real status queries; no forced PC,
// dummy front buffer, synthetic guest syscall or physical timing.
enum class FlipAction { immediate, waiting_timer, queue_only, missing_backing, wrong_timer, continue_after_done };
struct FlipCase {
    const char* name;
    FlipAction action=FlipAction::immediate;
    Change edit{};
    bool bad_descriptor=false;
    std::uint32_t reject_io=0,reject_method=0,reject_value=0;
};
void verify_headless_front(const RsxExperimentalHeadlessFlipState& h,const Memory& m,const RsxDrawPrefixState& q){
    CHECK(!h.pending && h.front && h.submitted==1 && h.completed==1 && h.reserved_pixels.empty());
    CHECK(h.front_pixels.size()==words*4 && h.front->selected.id==0 && h.front->quality==q);
    CHECK(h.front->guest_put==0x1554 && h.front->guest_get==0x1554 && h.front->guest_ref==UINT32_MAX && h.front->queue_io==0x154c);
    const auto& d=h.front->selected.descriptor;
    CHECK(d.offset==0 && d.pitch==5120 && d.width==1280 && d.height==720);
    CHECK(exact_memory(m,14)==182663);
    for(std::size_t i=0;i<oracle.size();++i){
        const auto k=4*i;
        const auto word=(std::uint32_t(h.front_pixels[k])<<24)|(std::uint32_t(h.front_pixels[k+1])<<16)|(std::uint32_t(h.front_pixels[k+2])<<8)|h.front_pixels[k+3];
        CHECK(word==oracle[i].color && word==m.read(0xc0000000u+k,4));
    }
}
void run_headless(const std::vector<std::uint8_t>& b,const FlipCase& c){
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_experimental_headless_prefix(exact_callbacks,
        {experimental_callbacks[0],experimental_callbacks[1],experimental_callbacks[2],experimental_callbacks[3]}));
    const auto& h=*proc.experimental_prefix_flip();
    CHECK(!h.pending && !h.front && h.submitted==0 && h.completed==0 && h.front_pixels.empty() && h.reserved_pixels.size()==words*4);
    CHECK(!proc.latch_experimental_prefix_flip(m) && !proc.latch_headless_flip(m));
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{"primitives.ppu.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    U total=0;Lv2Result r{};bool queued=false,latched=false,waited=false,done_observed=false,edit_site=false,descriptor_changed=false,timer_changed=false,backing_removed=false;
    unsigned seen=0;Memory foreign(1u<<25);Ppu foreign_cpu;
    while(total<100000){
        if(c.bad_descriptor && !descriptor_changed)if(const auto* imp=proc.imports().at_trap(p.pc);
            imp && imp->library=="cellGcmSys" && imp->nid==0xa53d12ae && p.gpr[3]==0){
            // Negative observer-only edit to the real registration argument;
            // still valid descriptor, but not the original drawn surface.
            CHECK(p.gpr[4]==0 && p.gpr[5]==5120 && p.gpr[6]==1280 && p.gpr[7]==720);
            p.gpr[6]=1279;descriptor_changed=true;
        }
        if(p.pc==0x13dc0 && proc.gcm_first_segment() && m.read(0x60100040,4)==0x1000){
            CHECK(!edit_site && m.read(0x60100044,4)==0x1000);edit_site=true;
            if(c.edit.at){CHECK(m.read(c.edit.at,4)==c.edit.before);m.write(c.edit.at,4,c.edit.after);}
        }
        if(c.action==FlipAction::wrong_timer && latched && p.pc==0x1fad4 && !timer_changed){
            // Deliberate observer-side argument corruption, not guest code.
            CHECK(p.gpr[11]==141 && p.gpr[3]==300);p.gpr[3]=301;timer_changed=true;
        }
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(proc.rsx_draw_prefix()->committed>seen){
            seen=proc.rsx_draw_prefix()->committed;CHECK(seen<=14);
            check_quality(*proc.rsx_draw_prefix(),seen,true);CHECK(exact_memory(m,seen)==lit_counts[seen-1]);
            CHECK(m.read(0x60100040,4)==0x1554 && m.read(0x60100048,4)==UINT32_MAX);
            // The final draw and distinct queued-flip transaction can be
            // observed after the same CPU step; GET accounts for both.
            CHECK(m.read(0x60100044,4)==(h.pending?0x1554u:ends[seen-1]));
        }
        if(h.pending&&!queued){
            queued=true;CHECK(!c.reject_io && seen==14 && total==18581 && proc.import_calls()==43);
            CHECK(!h.front && h.front_pixels.empty() && h.submitted==1 && h.completed==0 && !proc.flip_waiting()->done);
            CHECK(proc.flip_waiting()->status_known && proc.flip_waiting()->resets==1 && !proc.flip_waiting()->waiting_queries);
            CHECK(h.pending->selected.id==0 && h.pending->quality==*proc.rsx_draw_prefix());
            CHECK(h.pending->guest_put==0x1554 && h.pending->guest_get==0x1554 && h.pending->guest_ref==UINT32_MAX && h.pending->queue_io==0x154c);
            CHECK(m.read(0x60100040,4)==0x1554 && m.read(0x60100044,4)==0x1554 && m.read(0x60100048,4)==UINT32_MAX);
            CHECK(proc.rsx_fifo_stats().publishes==15 && proc.rsx_point_bridge()->committed_draws==14);
            CHECK(proc.rsx_primitive_state()->polygon_stipple==0u); // real preceding disable committed
            CHECK(exact_memory(m,14)==182663);
            CHECK(!proc.latch_experimental_prefix_flip(foreign) && !proc.latch_headless_flip(m) && !proc.advance_to(1));
            CHECK(!h.front && h.pending && !proc.flip_waiting()->done);
            std::cout<<c.name<<" actual queue retired="<<total<<" GET=PUT=0x1554 WAITING, uncalibrated mask0x400, front absent\n";
            if(c.action==FlipAction::missing_backing){
                // Remove only test-instance context backing *after* verified
                // queue. Color/depth still mapped; latch must refuse before
                // reading invalid control memory or publishing any front.
                CHECK(m.free_rsx_context());backing_removed=true;
                const auto before=*h.pending;
                CHECK(!proc.latch_experimental_prefix_flip(m) && h.pending && h.pending->quality==before.quality && h.pending->guest_get==before.guest_get);
                CHECK(!h.front && h.front_pixels.empty() && h.completed==0 && !proc.flip_waiting()->done);
                CHECK(exact_memory(m,14)==182663);break;
            }
        }
        if(queued&&!latched && (c.action==FlipAction::immediate || proc.flip_waiting()->waiting_queries==1)){
            CHECK(h.pending&&!h.front&&!proc.flip_waiting()->done);
            if(c.action!=FlipAction::immediate){
                CHECK(total==22639 && proc.import_calls()==45 && p.gpr[3]==1 && proc.flip_waiting()->waiting_queries==1);
                std::cout<<c.name<<" actual guest WAITING r3=1 retired="<<total<<"\n";
            }
            if(c.action==FlipAction::queue_only)break;
            CHECK(proc.latch_experimental_prefix_flip(m));latched=true;
            CHECK(proc.flip_waiting()->done && !proc.latch_experimental_prefix_flip(m));
            verify_headless_front(h,m,*proc.rsx_draw_prefix());
            std::cout<<c.name<<" actual color headless latch retired="<<total<<"; no physical present or timing\n";
        }
        if(r.cpu.reason==Stop::timer_wait){
            CHECK((c.action==FlipAction::waiting_timer || c.action==FlipAction::continue_after_done) && latched && !waited && total==22661 && proc.import_calls()==45);
            CHECK(r.syscall==141 && p.gpr[3]==300 && proc.wake_us()==300u && proc.clock_us()==0);
            CHECK(h.virtual_sleep_requests==1 && h.virtual_sleep_completions==0);
            CHECK(!proc.advance_to(301));CHECK(proc.advance_to(299));
            const auto early=proc.run(p,m,1);CHECK(early.cpu.reason==Stop::timer_wait && early.cpu.retired==0 && p.gpr[3]==300);
            const auto other=proc.run(foreign_cpu,foreign,0);CHECK(other.cpu.reason==Stop::model_limit && other.cpu.retired==0);
            CHECK(proc.wake_us()==300u && h.virtual_sleep_completions==0);
            CHECK(proc.advance_to(300));waited=true;
            std::cout<<c.name<<" actual syscall141 wait300us, early virtual poll blocked, explicit virtual clock advanced to300\n";
            continue;
        }
        if(latched && proc.flip_waiting()->completed_queries==1 && !done_observed){
            done_observed=true;
            CHECK(p.gpr[3]==0 && total==(waited?22681u:22639u) && proc.import_calls()==(waited?46u:45u));
            CHECK(proc.clock_us()==(waited?300u:0u) && h.virtual_sleep_requests==static_cast<unsigned>(waited) && h.virtual_sleep_completions==static_cast<unsigned>(waited));
            CHECK(!proc.wake_us() && !proc.advance_to(proc.clock_us()+1));
            verify_headless_front(h,m,*proc.rsx_draw_prefix());
            std::cout<<c.name<<" actual guest DONE r3=0 retired="<<total<<" imports="<<proc.import_calls()<<"; test checkpoint, not guest exit\n";
            if(c.action!=FlipAction::continue_after_done)break;
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(edit_site && seen==14);
    check_quality(*proc.rsx_draw_prefix(),14,true);
    if(c.reject_io){
        CHECK(!queued && !latched && !done_observed && r.cpu.reason==Stop::model_limit && proc.rsx_state_reject());
        CHECK(total==18581 && proc.import_calls()==43 && proc.rsx_state_reject()->io==c.reject_io && proc.rsx_state_reject()->method==c.reject_method && proc.rsx_state_reject()->value==c.reject_value);
        CHECK(proc.rsx_primitive_state()->polygon_stipple==1u); // failed tail retains prior state
        CHECK(m.read(0x60100044,4)==0x1544 && m.read(0x60100040,4)==0x1554 && m.read(0x60100048,4)==UINT32_MAX);
        CHECK(h.submitted==0 && h.completed==0 && !h.pending && !h.front && h.front_pixels.empty() && !proc.flip_waiting()->done);
        CHECK(exact_memory(m,14)==182663 && !proc.latch_experimental_prefix_flip(m));
        if(c.bad_descriptor)CHECK(descriptor_changed && proc.display_setup()->buffers[0]->width==1279);
    }else if(c.action==FlipAction::queue_only || c.action==FlipAction::missing_backing){
        CHECK(queued && !latched && !done_observed && h.pending && !h.front && h.front_pixels.empty() && !proc.flip_waiting()->done);
        CHECK(h.completed==0 && h.virtual_sleep_requests==0 && h.virtual_sleep_completions==0);
        CHECK((c.action==FlipAction::missing_backing)==backing_removed);
    }else if(c.action==FlipAction::wrong_timer){
        CHECK(queued && latched && timer_changed && !done_observed && !waited && r.cpu.reason==Stop::model_limit && r.syscall==141 && total==22661);
        CHECK(h.virtual_sleep_requests==0 && h.virtual_sleep_completions==0 && proc.clock_us()==0 && !proc.wake_us());
        verify_headless_front(h,m,*proc.rsx_draw_prefix());
    }else if(c.action==FlipAction::continue_after_done){
        // Guest genuinely continues into next publication after observing
        // first completed flip. The one-shot experimental diagnostic must
        // preserve its actual front when refusing the second publication.
        CHECK(queued && latched && waited && done_observed && r.cpu.reason==Stop::model_limit && total==22813 && proc.import_calls()==50);
        CHECK(proc.rsx_fifo_stats().publishes==15 && proc.rsx_state_reject() && proc.rsx_state_reject()->io==0x1554 && proc.rsx_state_reject()->method==0x324 && proc.rsx_state_reject()->value==0x01010101);
        CHECK(m.read(0x60100040,4)==0x1ab8 && m.read(0x60100044,4)==0x1554 && m.read(0x60100048,4)==UINT32_MAX);
        CHECK(proc.flip_waiting()->resets==2 && !proc.flip_waiting()->done && proc.flip_waiting()->completed_queries==1 && proc.flip_append()->commands==2);
        verify_headless_front(h,m,*proc.rsx_draw_prefix());
        std::cout<<c.name<<" next natural publication refused retired="<<total<<" imports="<<proc.import_calls()<<" PUT=0x1ab8 GET=0x1554 reject_io=0x"<<std::hex<<proc.rsx_state_reject()->io<<" method=0x"<<proc.rsx_state_reject()->method<<" value=0x"<<proc.rsx_state_reject()->value<<std::dec<<" first front preserved; actual next reset WAITING\n";
    }else{
        CHECK(queued && latched && done_observed && (waited==(c.action==FlipAction::waiting_timer)));
        CHECK(proc.flip_waiting()->waiting_queries==static_cast<unsigned>(waited) && proc.flip_waiting()->completed_queries==1 && h.completed==1);
        CHECK(!proc.latch_experimental_prefix_flip(m));
    }
    CHECK(proc.rsx_point_bridge()->committed_draws==14 && proc.rsx_point_bridge()->renderer_calls==14);
    CHECK(!proc.headless_flip());
    std::cout<<c.name<<" final committed_draws=14 verified_prefix=10 mask=0x400 surface=UNCALIBRATED_IDEAL_MODEL queued="<<queued<<" latched="<<latched<<" guest_done="<<done_observed<<"; no physical present/IRQ/FPS\n";
}
void run_headless_suite(const std::vector<std::uint8_t>& b,bool subset){
    {Lv2Process proc;auto missing=exact_callbacks;missing[8]=nullptr;
        CHECK(!proc.enable_rsx_experimental_headless_prefix(missing,{experimental_callbacks[0],experimental_callbacks[1],experimental_callbacks[2],experimental_callbacks[3]}));
        CHECK(!proc.enable_rsx_experimental_headless_prefix(exact_callbacks,{experimental_callbacks[0],experimental_callbacks[1],nullptr,experimental_callbacks[3]}));
        CHECK(!proc.rsx_draw_prefix() && !proc.experimental_prefix_flip());}
    if(subset)std::cout<<"Focused experimental headless ASan subset: immediate and waiting+timer DONE, wrong id, missing backing, wrong timer argument, natural second-publication refusal; other negative controls normal-only.\n";
    run_headless(b,{"immediate-host-latch",FlipAction::immediate});
    run_headless(b,{"guest-WAITING-latch-timer-DONE",FlipAction::waiting_timer});
    run_headless(b,{"wrong-id-existing-buffer",FlipAction::immediate,{0x30101550,0,1},false,0x154c,0xfeac,1});
    run_headless(b,{"missing-control-backing",FlipAction::missing_backing});
    run_headless(b,{"wrong-poll-timer-arg",FlipAction::wrong_timer});
    run_headless(b,{"natural-second-publication",FlipAction::continue_after_done});
    if(!subset){
        run_headless(b,{"queue-only-guest-WAITING",FlipAction::queue_only});
        run_headless(b,{"invalid-id",FlipAction::immediate,{0x30101550,0,8},false,0x154c,0xfeac,8});
        run_headless(b,{"malformed-flip-header",FlipAction::immediate,{0x3010154c,0x0004feac,0x0008feac},false,0x154c,0xfeac,0});
        run_headless(b,{"wrong-stipple-disable",FlipAction::immediate,{0x30101548,0,1},false,0x1544,0x147c,1});
        run_headless(b,{"wrong-display-descriptor",FlipAction::immediate,{},true,0x154c,0xfeac,0});
    }
    std::cout<<"experimental headless actual A/Z/front/quality/status checks="<<checks<<"; no physical present/IRQ/FPS\n";
}
enum class TwoFault { none, offset, acquire, label, buffer, id, smooth, latch_backing };
bool refuse_second_smooth(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(render_rsx_polygon_smooth_experimental(d,a,z));
    if(!d.second_original_buffer)return true;
    a[0]^=255;z[0]^=255;return false;
}
void verify_two_pixels(const Memory& m,unsigned n,const std::vector<std::uint8_t>& front,bool second){
    constexpr U a0=0xc0000000,a1=0xc0384000,z=0xc0708000;
    CHECK(front.size()==words*4);
    unsigned lit=0;
    for(U i=0;i<words;++i){
        const auto pixel=oracle[static_cast<std::size_t>(i)];
        const auto full=pixel.first<14?pixel.color:clear_a;
        const auto a=pixel.first<n?pixel.color:clear_a;
        CHECK(m.read(a0+i*4,4)==full);
        CHECK(m.read((second?a1:a0)+i*4,4)==a);
        CHECK(m.read(z+i*4,4)==(pixel.first<n?0u:clear_z));
        std::uint32_t f=0;for(unsigned b=0;b<4;++b)f=(f<<8)|front[4*i+b];
        CHECK(f==full);lit+=pixel.first<n;
    }
    CHECK(lit==lit_counts[n-1]);
}
void run_two(const std::vector<std::uint8_t>& b,TwoFault fault,bool capture){
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);CHECK(proc.enable_rsx_experimental_two_frame_prefix(exact_callbacks,
        {fault==TwoFault::smooth?refuse_second_smooth:experimental_callbacks[0],experimental_callbacks[1],experimental_callbacks[2],experimental_callbacks[3]}));
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{"primitives.ppu.elf"};CHECK(install_entry_arguments(p,m,args,{}));
    constexpr U label=Memory::rsx_context_base+2*Memory::rsx_device_bytes+0x10;
    auto& h=*proc.experimental_prefix_flip();
    CHECK(h.two_frames && h.second_pixels.size()==words*4);
    U total=0;Lv2Result r{};bool first_done=false,second_done=false,edited=false,descriptor_changed=false;
    unsigned seen=0;std::vector<std::uint8_t> first_front;std::vector<std::uint32_t> initial_a1;
    std::optional<RsxDrawPrefixState> first_quality;
    while(total<100000){
        if(fault==TwoFault::buffer && !descriptor_changed)if(const auto* imp=proc.imports().at_trap(p.pc);
            imp && imp->library=="cellGcmSys" && imp->nid==0xa53d12ae && p.gpr[3]==1){
            CHECK(p.gpr[4]==0x384000 && p.gpr[5]==5120 && p.gpr[6]==1280);p.gpr[6]=1279;descriptor_changed=true;
        }
        if(first_done && !edited && p.pc==0x13dc0 && m.read(0x60100040,4)==0x1554){
            CHECK(m.read(0x60100044,4)==0x1554 && h.front && h.front->selected.id==0 && !h.pending);
            initial_a1.reserve(words);
            for(U i=0;i<words;++i)initial_a1.push_back(static_cast<std::uint32_t>(m.read(0xc0384000+i*4,4)));
            for(unsigned k=0;k<16;k+=4)CHECK(m.read(label+k,4)==0);
            if(fault==TwoFault::offset){CHECK(m.read(0x301016d0,4)==0x10);m.write(0x301016d0,4,0x20);}
            if(fault==TwoFault::acquire){CHECK(m.read(0x301016d8,4)==0);m.write(0x301016d8,4,1);}
            if(fault==TwoFault::label)m.write(label,4,1);
            if(fault==TwoFault::id){CHECK(m.read(0x30101ab4,4)==1);m.write(0x30101ab4,4,0);}
            edited=true;
        }
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(h.pending && h.submitted==1 && proc.flip_waiting()->waiting_queries==1 && h.completed==0){
            CHECK(total==22639 && p.gpr[3]==1 && h.pending->selected.id==0 && h.label_releases==0);
            CHECK(m.read(label,4)!=0 && !h.front);
            CHECK(proc.latch_experimental_prefix_flip(m));
            CHECK(h.completed==1 && h.label_releases==1 && h.label_acquires==0 && h.front && h.front->selected.id==0);
            for(unsigned k=0;k<16;k+=4)CHECK(m.read(label+k,4)==0);
            first_front=h.front_pixels;first_quality=h.front->quality;
            check_quality(*first_quality,14,true);
            verify_two_pixels(m,14,first_front,false);
        }
        if(r.cpu.reason==Stop::timer_wait){
            CHECK(r.syscall==141 && p.gpr[3]==300 && h.completed==1 && !first_done);
            CHECK(!proc.advance_to(301) && proc.advance_to(300));continue;
        }
        if(!first_done && h.completed==1 && proc.flip_waiting()->completed_queries==1){
            CHECK(total==22681 && p.gpr[3]==0 && h.virtual_sleep_completions==1);first_done=true;
        }
        const auto& q=*proc.rsx_draw_prefix();
        if(q.display_buffer_index==1 && q.committed>seen){
            seen=q.committed;CHECK(h.front && h.front->selected.id==0 && h.front->quality==*first_quality);
            CHECK(h.front_pixels==first_front && h.first_surface_quality==first_quality && h.label_releases==1 && h.label_acquires==1);
            check_quality(q,seen,true,true);verify_two_pixels(m,seen,first_front,true);
            CHECK(m.read(0x60100048,4)==UINT32_MAX && m.read(0x60100040,4)==0x1ab8);
            CHECK(m.read(0x60100044,4)==(h.pending?0x1ab8u:ends[seen-1]+0x564u));
        }
        if(h.pending && h.submitted==2){
            CHECK((fault==TwoFault::none || fault==TwoFault::latch_backing) && seen==14 && total==22820 && h.completed==1);
            CHECK(h.pending->selected.id==1 && h.pending->selected.descriptor.offset==0x384000 &&
                h.pending->quality==q && h.pending->queue_io==0x1ab0 && !proc.flip_waiting()->done);
            CHECK(h.pending->guest_ref==UINT32_MAX && h.pending->guest_put==0x1ab8 && h.pending->guest_get==0x1ab8);
            CHECK(h.front_pixels==first_front && h.front->selected.id==0);
            if(fault==TwoFault::latch_backing){
                const auto pending=*h.pending;CHECK(m.free_rsx_context());
                CHECK(!proc.latch_experimental_prefix_flip(m) && h.pending && h.pending->quality==pending.quality &&
                    h.pending->selected.id==1 && h.completed==1 && h.label_releases==1 && h.label_acquires==1 &&
                    h.front->selected.id==0 && h.front_pixels==first_front && !proc.flip_waiting()->done);
                verify_two_pixels(m,14,first_front,true);
                std::cout<<"second latch missing control backing refused, prior front and pending quality preserved\n";return;
            }
            CHECK(proc.latch_experimental_prefix_flip(m) && !proc.latch_experimental_prefix_flip(m));
            CHECK(h.completed==2 && h.label_releases==2 && h.label_acquires==1 &&
                  h.front->selected.id==1 && h.front->quality==q && h.first_surface_quality==first_quality);
            verify_two_pixels(m,14,h.front_pixels,true);
            CHECK(h.front_pixels==first_front); // independent oracle: scene repeats, identity is descriptor.
            if(capture){
                std::ofstream a("second-front.argb",std::ios::binary);
                a.write(reinterpret_cast<const char*>(h.front_pixels.data()),static_cast<std::streamsize>(h.front_pixels.size()));
                std::ofstream z("second-depth.z24s8",std::ios::binary);
                for(U i=0;i<words*4;++i){const char v=static_cast<char>(m.read(0xc0708000+i,1));z.write(&v,1);}
            }
        }
        if(!second_done && h.completed==2 && proc.flip_waiting()->completed_queries==2){
            CHECK(total==26878 && proc.import_calls()==52 && p.gpr[3]==0 && proc.flip_waiting()->done);
            CHECK(proc.rsx_fifo_stats().publishes==30 && proc.rsx_point_bridge()->committed_draws==28);
            std::cout<<"two actual guest DONE retired="<<total<<" imports="<<proc.import_calls()<<" two separate headless latches, each mask0x400\n";
            second_done=true;if(capture)break;
        }
        if(r.cpu.reason!=Stop::budget)break;
    }
    CHECK(first_done && edited && first_quality);
    if(fault!=TwoFault::none){
        CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject() && h.completed==1 && h.submitted==1 &&
            !h.pending && h.front->selected.id==0 && h.front->quality==*first_quality && h.front_pixels==first_front && !proc.flip_waiting()->done);
        const auto& q=*proc.rsx_draw_prefix();
        if(fault==TwoFault::offset || fault==TwoFault::acquire || fault==TwoFault::label || fault==TwoFault::buffer){
            CHECK(seen==0 && q==*first_quality && h.label_acquires==0 && !h.first_surface_quality &&
                m.read(0x60100044,4)==0x1554 && total==22813);
            verify_two_pixels(m,14,first_front,false);
            CHECK(initial_a1.size()==words);
            for(U i=0;i<words;++i)CHECK(m.read(0xc0384000+i*4,4)==initial_a1[i]);
            if(fault==TwoFault::offset)CHECK(proc.rsx_state_reject()->io==0x16cc);
            if(fault==TwoFault::acquire || fault==TwoFault::label)CHECK(proc.rsx_state_reject()->io==0x16d4);
            if(fault==TwoFault::label)CHECK(m.read(label,4)==1);
            if(fault==TwoFault::buffer)CHECK(descriptor_changed);
        }else{
            CHECK(h.label_acquires==1 && h.first_surface_quality==first_quality);
            CHECK(q.committed==(fault==TwoFault::id?14:10) && q.display_buffer_index==1);
            CHECK(m.read(0x60100044,4)==(fault==TwoFault::id?0x1aa8:0x194c));
            check_quality(q,q.committed,true,true);verify_two_pixels(m,q.committed,first_front,true);
        }
        CHECK(!proc.latch_experimental_prefix_flip(m));
        std::cout<<"fault "<<static_cast<unsigned>(fault)<<" rollback GET="<<std::hex<<m.read(0x60100044,4)<<" reject="<<proc.rsx_state_reject()->io<<std::dec<<" first front preserved\n";
    }else {
        CHECK(second_done && h.completed==2 && h.submitted==2 && seen==14);
        if(!capture){
            CHECK(r.cpu.reason==Stop::model_limit && total==27010 && proc.import_calls()==56 &&
                proc.rsx_state_reject() && proc.rsx_state_reject()->io==0x1ab8 &&
                proc.rsx_state_reject()->method==0x324 && proc.rsx_state_reject()->value==0x01010101);
            CHECK(m.read(0x60100040,4)==0x201c && m.read(0x60100044,4)==0x1ab8 &&
                m.read(0x60100048,4)==UINT32_MAX && proc.flip_append()->commands==3 &&
                proc.flip_waiting()->resets==3 && !proc.flip_waiting()->done && !h.pending &&
                h.label_releases==2 && h.label_acquires==1 && proc.rsx_fifo_stats().publishes==30 &&
                h.front->selected.id==1 && h.front->quality==*proc.rsx_draw_prefix() &&
                h.first_surface_quality==first_quality);
            verify_two_pixels(m,14,h.front_pixels,true);CHECK(!proc.latch_experimental_prefix_flip(m));
            std::cout<<"third genuine PUT=201c refused at GET=1ab8, second front preserved\n";
        }
    }
}
void run_two_suite(const std::vector<std::uint8_t>& b,bool subset,bool capture){
    run_two(b,TwoFault::none,capture);
    if(!capture){run_two(b,TwoFault::label,false);run_two(b,TwoFault::smooth,false);
        if(!subset){run_two(b,TwoFault::offset,false);run_two(b,TwoFault::acquire,false);run_two(b,TwoFault::buffer,false);run_two(b,TwoFault::id,false);run_two(b,TwoFault::latch_backing,false);}}
    std::cout<<"two-frame full-reference actual A0/A1/Z/quality checks="<<checks<<" no physical PS3 fidelity or present/FPS\n";
}
int main(int argc,char** argv){
    const auto flag=argc==16?std::string_view(argv[15]):std::string_view{};
    const bool subset=flag=="--sanitizer-subset",headless=flag=="--headless-flip"||flag=="--headless-flip-subset";
    const bool two=flag=="--two-frame"||flag=="--two-frame-subset"||flag=="--two-frame-capture";
    if(subset||headless||two)--argc;
    CHECK(argc==15);const auto b=read_file(argv[1]);CHECK(b.size()==196632);prepare_oracle(argv);
    if(two){run_two_suite(b,flag=="--two-frame-subset",flag=="--two-frame-capture");return 0;}
    if(headless){run_headless_suite(b,flag=="--headless-flip-subset");return 0;}
    constexpr RsxExperimentalPolygonCallbacks smooth_only{render_rsx_polygon_smooth_experimental};
    {Lv2Process proc;auto missing=exact_callbacks;missing[8]=nullptr;
        CHECK(!proc.enable_rsx_experimental_smooth_prefix(missing,smooth_only));
        CHECK(!proc.enable_rsx_experimental_smooth_prefix(exact_callbacks,{nullptr,render_rsx_polygon_points}));
        CHECK(!proc.enable_rsx_experimental_smooth_prefix(exact_callbacks,{render_rsx_polygon_smooth_experimental,nullptr,render_rsx_polygon_line}));
        CHECK(!proc.enable_rsx_experimental_smooth_prefix(exact_callbacks,{render_rsx_polygon_smooth_experimental,render_rsx_polygon_points,nullptr,render_rsx_polygon_stipple}));
        CHECK(!proc.rsx_draw_prefix() && !proc.rsx_point_bridge());}
    if(subset)std::cout<<"Focused experimental ASan subset: exact-only baseline, smooth-only, smooth refusal, wrong smooth state, full fourteen, later line refusal; other experimental negatives normal-only.\n";
    run(b,{"exact-only",10,10,0,false,{},0x1408,0x1808,10});
    run(b,{"smooth-only",11,11,0,false,{},0x1440,0x1808,10});
    run(b,{"refuse-smooth",11,10,11,false,{},0x1420,0x1814,0});
    run(b,{"wrong-smooth-flag",11,10,0,false,{{{0x301013f4,1,0},{}}},0x1420,0x1814,0});
    run(b,{"all-fourteen",14,14,0,false,{},0x154c,0xfeac,0});
    run(b,{"refuse-later-line",14,12,13,false,{},0x1488,0x1814,0});
    if(!subset){
        run(b,{"accidental-pointer-exact-api",10,9,0,true,{},0x13e8,0x1814,0});
        run(b,{"wrong-smooth-count7",11,10,0,false,{{{0x30101414,0x05000054,0x06000054},{}}},0x1410,0x1814,0x06000054});
        run(b,{"wrong-smooth-count5",11,10,0,false,{{{0x30101414,0x05000054,0x04000054},{}}},0x1410,0x1814,0x04000054});
        run(b,{"wrong-smooth-start85",11,10,0,false,{{{0x30101414,0x05000054,0x05000055},{}}},0x1410,0x1814,0x05000055});
        run(b,{"wrong-smooth-back",11,10,0,false,{{{0x301013ec,0x1b02,0x1b01},{}}},0x1420,0x1814,0});
        run(b,{"wrong-stipple-instead-of-smooth",11,10,0,false,{{{0x301013f0,0x00041838,0x0004147c},{}}},0x1420,0x1814,0});
        run(b,{"points-only-after-smooth",12,12,0,false,{},0x1470,0x1808,10});
        run(b,{"line-only-after-smooth",13,13,0,false,{},0x152c,0x1808,10});
        run(b,{"refuse-later-points",14,11,12,false,{},0x1458,0x1814,0});
        run(b,{"refuse-later-stipple",14,13,14,false,{},0x1544,0x1814,0});
    }
    std::cout<<"experimental cumulative A/Z/GET/quality checks="<<checks<<"; ideal mathematical model not PS3 exact, no flip/present\n";
}
