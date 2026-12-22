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
void check_quality(const RsxDrawPrefixState& q,unsigned n,bool experimental){
    CHECK(q.committed==n && q.verified_prefix_draws==std::min(n,10u));
    CHECK(q.reference_mode==(experimental?RsxPrefixMode::experimental_ideal_smooth:RsxPrefixMode::exact_only));
    const bool taint=n>10;
    CHECK(q.uncalibrated_draw_mask==(taint?0x400u:0u));
    CHECK(q.surface_quality==(taint?RsxDrawQuality::uncalibrated_ideal_smooth:n?RsxDrawQuality::verified_host_reference:RsxDrawQuality::uncommitted));
    CHECK(q.experimental_model==(taint?RsxExperimentalModel::ideal_area_integral_smooth_polygon_v1:RsxExperimentalModel::none));
    CHECK(q.first_uncalibrated_ordinal==(taint?std::optional<std::uint32_t>{10}:std::nullopt));
    CHECK(q.first_uncalibrated_begin_io==(taint?std::optional<std::uint32_t>{0x1408}:std::nullopt));
    for(unsigned i=0;i<14;++i){
        if(i<n){CHECK(q.begin[i]==begins[i] && q.end[i]==ends[i] && q.mode[i]==modes[i]);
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
int main(int argc,char** argv){
    const bool subset=argc==16 && std::string_view(argv[15])=="--sanitizer-subset";
    if(subset)--argc;
    CHECK(argc==15);const auto b=read_file(argv[1]);CHECK(b.size()==196632);prepare_oracle(argv);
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
