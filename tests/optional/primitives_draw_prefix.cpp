#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include "cellseed/rsx_points_cpu.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace cellseed;
using U=std::uint64_t;
std::uint64_t checks=0;
std::vector<std::uint8_t> strip_reference,loop_reference,triangles_reference,triangle_strip_reference,triangle_fan_reference,quad_strip_reference,quads_reference,polygon_fill_reference;
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
// Separate analytic oracle from the independent old host-reference probes:
// known observed four 5x5 point footprints, two integer-centered horizontal
// 128-column lines and actual captured vertex color gradients.
// No renderer logic or output used to construct the expectation.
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
            // Exact rational interpolation at pixel centers; no rounding tie.
            const auto t=255u*(2*j+1);
            const auto b=(t+128u)/256u;
            const auto a=255u-b;
            return y==665?(a<<8)|b:a<<16;
        }
    }
    return 0x40404040u;
}
std::uint32_t color_oracle(unsigned x,unsigned y,unsigned scopes){
    auto prior=first_two_oracle(x,y,scopes);
    // Independently measured per-scope Vulkan raw RGBA (hash pinned), merged
    // in guest order. The original captured foregrounds are disjoint, so
    // each new foreground must still correspond to an untouched clear word.
    const auto i=(static_cast<std::size_t>(y)*1280+x)*4;
    const auto merge=[&](const std::vector<std::uint8_t>& r){
        const auto color=(std::uint32_t(r[i+3])<<24)|(std::uint32_t(r[i])<<16)|
                         (std::uint32_t(r[i+1])<<8)|std::uint32_t(r[i+2]);
        if(color==0x40404040u)return;
        CHECK(prior==0x40404040u);
        prior=color;
    };
    if(scopes>=3)merge(strip_reference);
    if(scopes>=4)merge(loop_reference);
    if(scopes>=5)merge(triangles_reference);
    if(scopes>=6)merge(triangle_strip_reference);
    if(scopes>=7)merge(triangle_fan_reference);
    if(scopes>=8)merge(quad_strip_reference);
    if(scopes>=9)merge(quads_reference);
    if(scopes>=10)merge(polygon_fill_reference);
    return prior;
}
bool reject_polygon_fill(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==78 && d.count==6);CHECK(render_rsx_polygon_fill(d,a,z));z[0]^=255;return false;
}
bool reject_quads(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==48 && d.count==8);CHECK(render_rsx_quads(d,a,z));a[0]^=255;return false;
}
bool reject_quad_strip(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==40 && d.count==8);CHECK(render_rsx_quad_strip(d,a,z));z[0]^=255;return false;
}
bool reject_triangle_fan(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==32 && d.count==8);CHECK(render_rsx_triangle_fan(d,a,z));a[0]^=255;return false;
}
bool reject_triangle_strip(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==24 && d.count==8);CHECK(render_rsx_triangle_strip(d,a,z));z[0]^=255;return false;
}
bool reject_triangles(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(d.first==16 && d.count==8);CHECK(render_rsx_triangle_list(d,a,z));a[0]^=255;return false;
}
bool reject_loop(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(render_rsx_smooth_line_loop(d,a,z));z[0]^=255;return false;
}
bool reject_strip(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(render_rsx_wide_line_strip(d,a,z));a[0]^=255;return false;
}
bool reject_points(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(render_rsx_points(d,a,z));a[0]^=255;return false;
}
bool reject_lines(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(render_rsx_stippled_horizontal_lines(d,a,z));z[0]^=255;return false;
}
void run(const std::vector<std::uint8_t>& b,unsigned expected,bool prefix,bool fail_first=false,bool fail_second=false,bool third=false,bool fail_third=false,bool fourth=false,bool fail_fourth=false,bool fifth=false,bool fail_fifth=false,std::uint32_t wrong_draw=0,bool sixth=false,bool fail_sixth=false,bool seventh=false,bool fail_seventh=false,bool eighth=false,bool fail_eighth=false,bool ninth=false,bool fail_ninth=false,bool tenth=false,bool fail_tenth=false,std::uint32_t bad_back_mode=0){
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);
    CHECK(prefix?proc.enable_rsx_draw_prefix(fail_first?reject_points:render_rsx_points,fail_second?reject_lines:render_rsx_stippled_horizontal_lines,third?(fail_third?reject_strip:render_rsx_wide_line_strip):nullptr,
                     fourth?(fail_fourth?reject_loop:render_rsx_smooth_line_loop):nullptr,
                     fifth?(fail_fifth?reject_triangles:render_rsx_triangle_list):nullptr,
                     sixth?(fail_sixth?reject_triangle_strip:render_rsx_triangle_strip):nullptr,
                     seventh?(fail_seventh?reject_triangle_fan:render_rsx_triangle_fan):nullptr,
                     eighth?(fail_eighth?reject_quad_strip:render_rsx_quad_strip):nullptr,
                     ninth?(fail_ninth?reject_quads:render_rsx_quads):nullptr,
                     tenth?(fail_tenth?reject_polygon_fill:render_rsx_polygon_fill):nullptr):
                 proc.enable_rsx_point_bridge(render_rsx_points));
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{"primitives.ppu.elf"};
    CHECK(install_entry_arguments(p,m,args,{}));
    constexpr U a=0xc0000000,z=0xc0708000,words=1280*720;
    std::vector<std::uint32_t> before;U total=0;Lv2Result r{};
    unsigned seen=0;
    const auto exact_quality=[&](unsigned n){
        if(!prefix){CHECK(!proc.rsx_draw_prefix());return;}
        const auto& q=*proc.rsx_draw_prefix();
        constexpr std::array<std::uint32_t,10> begin{0x1220,0x1260,0x1298,0x12d0,0x1300,0x1328,0x1350,0x1378,0x13a0,0x13d0};
        CHECK(q.reference_mode==RsxPrefixMode::exact_only && q.committed==n && q.verified_prefix_draws==n && q.uncalibrated_draw_mask==0);
        CHECK(q.surface_quality==(n?RsxDrawQuality::verified_host_reference:RsxDrawQuality::uncommitted));
        CHECK(q.experimental_model==RsxExperimentalModel::none && !q.first_uncalibrated_ordinal && !q.first_uncalibrated_begin_io);
        for(unsigned i=0;i<q.scope_quality.size();++i){
            CHECK(q.scope_quality[i]==(i<n?RsxDrawQuality::verified_host_reference:RsxDrawQuality::uncommitted));
            if(i<n)CHECK(q.begin[i]==begin[i]);
            else CHECK(q.begin[i]==0 && q.end[i]==0 && q.mode[i]==0);
        }
    };
    const auto exact=[&](unsigned n){
        exact_quality(n);
        unsigned lit=0;
        for(unsigned y=0;y<720;++y)for(unsigned x=0;x<1280;++x){
            const auto expected_pixel=color_oracle(x,y,n);
            const auto drawn=expected_pixel!=0x40404040;
            lit+=drawn;
            const U pos=4*(static_cast<U>(y)*1280+x);
            CHECK(m.read(a+pos,4)==expected_pixel);
            CHECK(m.read(z+pos,4)==(drawn?0u:0xffffff00u));
        }
        CHECK(lit==(n==1?100u:n==2?184u:n==3?2269u:n==4?3443u:n==5?17267u:n==6?49523u:n==7?78283u:n==8?110539u:n==9?131275u:156155u));
        if(n>=6){
            // Two independently derived same-depth conflicting strip samples:
            // original captured attributes + floating barycentric oracle
            // predict earlier-triangle winners versus later conflicting losers.
            // Actual guest pixel must preserve first hit at depth zero (LESS).
            const U one=4*(404u*1280u+112u),two=4*(465u*1280u+288u);
            CHECK(m.read(a+one,4)==0x009e0014u && m.read(a+one,4)!=0x00a81400u && m.read(z+one,4)==0);
            CHECK(m.read(a+two,4)==0x0000366eu && m.read(a+two,4)!=0x005b6341u && m.read(z+two,4)==0);
        }
        if(n>=7){
            // Actual fan witnesses: floating barycentric reference from the
            // original captured attributes gives first-hit exact colors vs
            // later equal-depth overlapping triangles' different colors.
            const U one=4*(437u*1280u+451u),two=4*(479u*1280u+479u),
                    three=4*(452u*1280u+543u),four=4*(422u*1280u+596u);
            CHECK(m.read(a+one,4)==0x009d5b07u && m.read(a+one,4)!=0x00966200u && m.read(z+one,4)==0);
            CHECK(m.read(a+two,4)==0x003a863fu && m.read(a+two,4)!=0x0000c500u && m.read(z+two,4)==0);
            CHECK(m.read(a+three,4)==0x00008500u && m.read(a+three,4)!=0x007a8203u && m.read(z+three,4)==0);
            CHECK(m.read(a+four,4)==0x00c03c03u && m.read(a+four,4)!=0x00b93f00u && m.read(z+four,4)==0);
            // Original fan's fourth assembled triangle is collinear on
            // y=504. It must not turn into a line or add fringe pixels.
            for(U x=448;x<768;++x){
                const U off=4*(504u*1280u+x);
                CHECK(m.read(a+off,4)==0x40404040u && m.read(z+off,4)==0xffffff00u);
            }
        }
        if(n>=8){
            // Actual quad-strip witnesses: independent floating reference
            // establishes same-depth first hit and measured diagonal; an
            // alternative diagonal has identical density but different RGB.
            const U one=4*(404u*1280u+880u),two=4*(465u*1280u+1056u),
                    three=4*(403u*1280u+1048u),four=4*(449u*1280u+1030u),five=4*(488u*1280u+915u);
            CHECK(m.read(a+one,4)==0x009e0014u && m.read(a+one,4)!=0x00a81400u && m.read(z+one,4)==0);
            CHECK(m.read(a+two,4)==0x0000366eu && m.read(a+two,4)!=0x005b6341u && m.read(z+two,4)==0);
            CHECK(m.read(a+three,4)==0x00ce0012u && m.read(a+three,4)!=0x00bc1200u && m.read(z+three,4)==0);
            CHECK(m.read(a+four,4)==0x0000314du && m.read(a+four,4)!=0x0031007eu && m.read(z+four,4)==0);
            CHECK(m.read(a+five,4)==0x002534a6u && m.read(a+five,4)!=0x00005982u && m.read(z+five,4)==0);
        }
        if(n>=9){
            // Two self-crossing quads: reversing original triangle order
            // changes first-hit colors but not coverage. The independent
            // alternate bow-tie diagonal also changes actual coverage.
            const U one=4*(275u*1280u+67u),two=4*(275u*1280u+259u),
                    three=4*(263u*1280u+66u),four=4*(263u*1280u+159u),five=4*(238u*1280u+85u);
            CHECK(m.read(a+one,4)==0x009d5b07u && m.read(a+one,4)!=0x00966200u && m.read(z+one,4)==0);
            CHECK(m.read(a+two,4)==0x009d5b07u && m.read(a+two,4)!=0x00966200u && m.read(z+two,4)==0);
            CHECK(m.read(a+three,4)==0x00b94105u && m.read(a+three,4)!=0x40404040u && m.read(z+three,4)==0);
            CHECK(m.read(a+four,4)==0x40404040u && m.read(a+four,4)!=0x00004105u && m.read(z+four,4)==0xffffff00u);
            CHECK(m.read(a+five,4)==0x00ca0b00u && m.read(a+five,4)!=0x00d4000bu && m.read(z+five,4)==0);
        }
        if(n==10){
            // Actual fractional BACK FILL: independent unrounded floating
            // oracle distinguishes pivot0 from each of five alternative fan
            // pivots, and from conflating 8-bit coverage snap with color
            // interpolation. The measured witnesses have exact depth zero.
            const U one=4*(239u*1280u+596u),two=4*(254u*1280u+572u),
                    three=4*(239u*1280u+597u),four=4*(239u*1280u+608u),
                    five=4*(249u*1280u+568u),six=4*(254u*1280u+568u),seven=4*(264u*1280u+709u);
            CHECK(m.read(a+one,4)==0x00eb0314u && m.read(a+one,4)!=0x00df201au && m.read(z+one,4)==0);
            CHECK(m.read(a+two,4)==0x00da253cu && m.read(a+two,4)!=0x00f40061u && m.read(z+two,4)==0);
            CHECK(m.read(a+three,4)==0x00e90216u && m.read(a+three,4)!=0x00ef1d00u && m.read(a+three,4)!=0x00dd221au && m.read(z+three,4)==0);
            CHECK(m.read(a+four,4)==0x00d90c1au && m.read(a+four,4)!=0x00c7380du && m.read(z+four,4)==0);
            CHECK(m.read(a+five,4)==0x00f30c3du && m.read(a+five,4)!=0x00f30c3eu && m.read(z+five,4)==0);
            CHECK(m.read(a+six,4)==0x00e71849u && m.read(a+six,4)!=0x00e81749u && m.read(z+six,4)==0);
            CHECK(m.read(a+seven,4)==0x006b0490u && m.read(a+seven,4)!=0x006a0490u && m.read(z+seven,4)==0);
        }
        std::cout<<"prefix="<<n<<" A/Z exact words="<<words*2<<" colored="<<lit<<" GET=0x"<<std::hex<<m.read(0x60100044,4)<<std::dec<<"\n";
    };
    while(total<100000){
        if(p.pc==0x13dc0 && proc.gcm_first_segment() && m.read(0x60100040,4)==0x1000){
            CHECK(before.empty() && m.read(0x60100044,4)==0x1000);
            CHECK(m.data_prefix(a,words*4,false)==words*4 && m.data_prefix(z,words*4,false)==words*4);
            before.reserve(static_cast<std::size_t>(words*2));
            for(U base:{a,z})for(U i=0;i<words;++i)before.push_back(static_cast<std::uint32_t>(m.read(base+4*i,4)));
            // Negative observer-only controls: after the original guest writes
            // FIFO and before PUT, substitute only one fifth-through-tenth DRAW_ARRAYS word.
            // Main positive and all earlier profiles run unchanged original ELF.
            if(wrong_draw){
                const U at=tenth?0x301013d8u:ninth?0x301013a8u:eighth?0x30101380u:seventh?0x30101358u:sixth?0x30101330u:0x30101308u;
                CHECK(m.read(at,4)==0x00041814u && m.read(at+4,4)==(tenth?0x0500004eu:ninth?0x07000030u:eighth?0x07000028u:seventh?0x07000020u:sixth?0x07000018u:0x07000010u));
                m.write(at+4,4,wrong_draw);
            }
            // Separate observer-only valid-but-unsupported BACK LINE mode:
            // accepted state staging alone must not publish the tenth draw.
            if(bad_back_mode){
                CHECK(m.read(0x301013b8,4)==0x0004182cu && m.read(0x301013bc,4)==0x1b02u);
                m.write(0x301013bc,4,bad_back_mode);
            }
        }
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(prefix && proc.rsx_draw_prefix()->committed>seen){
            // service_rsx_context runs on both sides of one CPU step;
            // two fully committed draw units can be observed together.
            // Their individual stored end markers are checked below.
            seen=proc.rsx_draw_prefix()->committed;CHECK(seen<=expected);
            CHECK(m.read(0x60100040,4)==0x1554);
            CHECK(m.read(0x60100044,4)==(seen==1?0x1238u:seen==2?0x1278u:seen==3?0x12b0u:seen==4?0x12e8u:seen==5?0x1318u:seen==6?0x1340u:seen==7?0x1368u:seen==8?0x1390u:seen==9?0x13b8u:0x13e8u));
            CHECK(m.read(0x60100048,4)==UINT32_MAX);
            exact(seen);
        }
        if(r.cpu.reason!=Stop::budget)break;
        CHECK(r.cpu.retired==1);
    }
    CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject() && proc.import_calls()==43 && before.size()==words*2);
    CHECK(total==(expected>=10?18579u:expected>=8?18578u:expected>=6?18577u:expected>=4?18576u:expected>=2?18575u:18574u));
    CHECK(seen==expected && proc.rsx_point_bridge()->committed_draws==expected && proc.rsx_fifo_stats().publishes==expected);
    exact_quality(expected);
    CHECK(m.read(0x60100040,4)==0x1554 && m.read(0x60100044,4)==(expected==10?0x13e8u:expected==9?0x13b8u:expected==8?0x1390u:expected==7?0x1368u:expected==6?0x1340u:expected==5?0x1318u:expected==4?0x12e8u:expected==3?0x12b0u:expected==2?0x1278u:expected==1?0x1238u:0x1000u));
    CHECK(m.read(0x60100048,4)==UINT32_MAX && proc.flip_waiting()->status_known && !proc.flip_waiting()->done);
    CHECK(!proc.headless_flip());
    if(expected){
        CHECK(proc.rsx_clear_state()->clears==1 && proc.rsx_surface_state()->complete);
        exact(expected); // prior prefix survives after later refusal or unsupported mode
        CHECK(proc.rsx_primitive_state()->point_size==(expected>=2?0x3f800000u:0x40a00000u));
        CHECK(proc.rsx_primitive_state()->line_stipple==(expected>=3?0u:expected==2?1u:std::optional<std::uint32_t>{}));
        if(expected==3){
            CHECK(proc.rsx_primitive_state()->line_width==40);
            CHECK(!proc.rsx_primitive_state()->line_smooth.value_or(0));
        }
        if(expected>=4){
            CHECK(proc.rsx_primitive_state()->line_width==8);
            CHECK(proc.rsx_primitive_state()->line_smooth==(expected==4?1u:0u));
        }
    }else{
        CHECK(!proc.rsx_clear_state()->clears && !proc.rsx_surface_state()->complete);
        std::size_t j=0;for(U base:{a,z})for(U i=0;i<words;++i)CHECK(m.read(base+4*i,4)==before[j++]);
    }
    const auto& reject=*proc.rsx_state_reject();
    if(expected>=2){
        if(expected==2 && !third)CHECK(reject.method==0x1808 && reject.io==0x1298 && reject.value==4);
        if(expected==2 && fail_third)CHECK(reject.method==0x1814 && reject.io==0x12b0);
        CHECK(proc.rsx_draw_prefix()->end[0]==0x1238 && proc.rsx_draw_prefix()->end[1]==0x1278 &&
              proc.rsx_draw_prefix()->mode[0]==1 && proc.rsx_draw_prefix()->mode[1]==2);
    }
    if(expected>=3){
        if(expected==3 && !fourth)CHECK(reject.method==0x1808 && reject.io==0x12d0 && reject.value==3);
        if(expected==3 && fail_fourth)CHECK(reject.method==0x1814 && reject.io==0x12e8);
        CHECK(proc.rsx_draw_prefix()->end[2]==0x12b0 && proc.rsx_draw_prefix()->mode[2]==4);
    }
    if(expected>=4){
        if(expected==4 && !fifth)CHECK(reject.method==0x1808 && reject.io==0x1300 && reject.value==5);
        if(expected==4 && fail_fifth)CHECK(reject.method==0x1814 && reject.io==0x1318);
        if(expected==4 && wrong_draw)CHECK(reject.method==0x1814 && reject.io==0x1308 && reject.value==wrong_draw);
        CHECK(proc.rsx_draw_prefix()->end[3]==0x12e8 && proc.rsx_draw_prefix()->mode[3]==3);
    }
    if(expected>=5){
        if(expected==5 && !sixth)CHECK(reject.method==0x1808 && reject.io==0x1328 && reject.value==6);
        if(expected==5 && fail_sixth)CHECK(reject.method==0x1814 && reject.io==0x1340);
        if(expected==5 && wrong_draw)CHECK(reject.method==0x1814 && reject.io==0x1330 && reject.value==wrong_draw);
        CHECK(proc.rsx_draw_prefix()->end[4]==0x1318 && proc.rsx_draw_prefix()->mode[4]==5);
    }
    if(expected>=6){
        if(expected==6 && !seventh)CHECK(reject.method==0x1808 && reject.io==0x1350 && reject.value==7);
        if(expected==6 && fail_seventh)CHECK(reject.method==0x1814 && reject.io==0x1368);
        if(expected==6 && wrong_draw)CHECK(reject.method==0x1814 && reject.io==0x1358 && reject.value==wrong_draw);
        CHECK(proc.rsx_draw_prefix()->end[5]==0x1340 && proc.rsx_draw_prefix()->mode[5]==6);
    }
    if(expected>=7){
        if(expected==7 && !eighth)CHECK(reject.method==0x1808 && reject.io==0x1378 && reject.value==9);
        if(expected==7 && fail_eighth)CHECK(reject.method==0x1814 && reject.io==0x1390);
        if(expected==7 && wrong_draw)CHECK(reject.method==0x1814 && reject.io==0x1380 && reject.value==wrong_draw);
        CHECK(proc.rsx_draw_prefix()->end[6]==0x1368 && proc.rsx_draw_prefix()->mode[6]==7);
    }
    if(expected>=8){
        if(expected==8 && !ninth)CHECK(reject.method==0x1808 && reject.io==0x13a0 && reject.value==8);
        if(expected==8 && fail_ninth)CHECK(reject.method==0x1814 && reject.io==0x13b8);
        if(expected==8 && wrong_draw)CHECK(reject.method==0x1814 && reject.io==0x13a8 && reject.value==wrong_draw);
        CHECK(proc.rsx_draw_prefix()->end[7]==0x1390 && proc.rsx_draw_prefix()->mode[7]==9);
    }
    if(expected>=9){
        if(expected==9 && !tenth)CHECK(reject.method==0x1808 && reject.io==0x13d0 && reject.value==10);
        if(expected==9 && (fail_tenth||bad_back_mode))CHECK(reject.method==0x1814 && reject.io==0x13e8);
        if(expected==9 && wrong_draw)CHECK(reject.method==0x1814 && reject.io==0x13d8 && reject.value==wrong_draw);
        CHECK(proc.rsx_draw_prefix()->end[8]==0x13b8 && proc.rsx_draw_prefix()->mode[8]==8);
        if(expected==9){
            // Next polygon's back-fill/line word staged, not committed.
            CHECK(!proc.rsx_primitive_state()->back_polygon_mode.has_value());
        }
    }
    if(expected==10){
        // Original next scope is also mode10, but its explicit smooth
        // enable is unsupported. Staged smooth bit must not leak: bounded
        // unsmoothed BACK FILL callback deliberately stops at ten scopes.
        CHECK(reject.method==0x1808 && reject.io==0x1408 && reject.value==10);
        CHECK(proc.rsx_draw_prefix()->end[9]==0x13e8 && proc.rsx_draw_prefix()->mode[9]==10);
        CHECK(proc.rsx_primitive_state()->back_polygon_mode==0x1b02u && !proc.rsx_primitive_state()->front_polygon_mode.has_value());
        CHECK(!proc.rsx_primitive_state()->polygon_smooth.has_value() && !proc.rsx_primitive_state()->polygon_stipple.has_value());
        CHECK(m.read(0x301013f0,4)==0x00041838u && m.read(0x301013f4,4)==1u);
    }
    if(fail_first||fail_second||fail_third||fail_fourth||fail_fifth||fail_sixth||fail_seventh||fail_eighth||fail_ninth||fail_tenth||bad_back_mode)CHECK(proc.rsx_point_bridge()->renderer_refused);
    if(wrong_draw)CHECK(!proc.rsx_point_bridge()->renderer_refused);
    // One callback per committed scope; a refusing callback was actually
    // invoked, malformed DRAW_ARRAYS and unsupported next BEGIN were not.
    const unsigned refusals=static_cast<unsigned>(fail_first||fail_second||fail_third||fail_fourth||fail_fifth||fail_sixth||fail_seventh||fail_eighth||fail_ninth||fail_tenth||bad_back_mode);
    CHECK(proc.rsx_point_bridge()->renderer_calls==expected+refusals);
    std::cout<<"original stop retired="<<total<<" imports="<<proc.import_calls()<<" committed_prefixes="<<expected
             <<" reject_io=0x"<<std::hex<<reject.io<<" method=0x"<<reject.method<<" value=0x"<<reject.value<<std::dec<<" no flip/frame\n";
}
int main(int argc,char** argv){
    const bool subset=(argc==9 || argc==10 || argc==11) && std::string_view(argv[argc-1])=="--sanitizer-subset";
    if(subset){
        --argc;
        if(argc==8)std::cout<<"Sanitizer subset: all older positive profiles, no-renderer baseline, seventh refusal, eighth success/refusal/three malformed ranges; other earlier negatives excluded.\n";
        else if(argc==9)std::cout<<"Sanitizer subset: all older positive profiles, no-renderer baseline, eighth refusal, ninth success/refusal/three malformed ranges; other earlier negatives excluded.\n";
        else std::cout<<"Sanitizer subset: all older positive profiles, no-renderer baseline, ninth refusal, tenth success/refusal/three malformed ranges/wrong BACK mode; other earlier negatives excluded.\n";
    }
    CHECK(argc>=2&&argc<=10);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};CHECK(b.size()==196632);
    run(b,2,true);
    if(!subset){run(b,1,true,false,true);run(b,0,true,true);}
    run(b,0,false);
    if(argc>=3){
        std::ifstream ref(argv[2],std::ios::binary);CHECK(ref);
        strip_reference.assign(std::istreambuf_iterator<char>(ref),{});
        CHECK(strip_reference.size()==1280u*720u*4u);
        run(b,3,true,false,false,true);
        if(!subset)run(b,2,true,false,false,true,true);
    }
    if(argc>=4){
        std::ifstream ref(argv[3],std::ios::binary);CHECK(ref);
        loop_reference.assign(std::istreambuf_iterator<char>(ref),{});
        CHECK(loop_reference.size()==1280u*720u*4u);
        Lv2Process reject_hole;
        CHECK(!reject_hole.enable_rsx_draw_prefix(render_rsx_points,render_rsx_stippled_horizontal_lines,nullptr,render_rsx_smooth_line_loop));
        CHECK(!reject_hole.rsx_draw_prefix() && !reject_hole.rsx_point_bridge());
        run(b,4,true,false,false,true,false,true);
        if(!subset)run(b,3,true,false,false,true,false,true,true);
    }
    if(argc>=5){
        std::ifstream ref(argv[4],std::ios::binary);CHECK(ref);
        triangles_reference.assign(std::istreambuf_iterator<char>(ref),{});
        CHECK(triangles_reference.size()==1280u*720u*4u);
        Lv2Process reject_hole;
        CHECK(!reject_hole.enable_rsx_draw_prefix(render_rsx_points,render_rsx_stippled_horizontal_lines,render_rsx_wide_line_strip,nullptr,render_rsx_triangle_list));
        CHECK(!reject_hole.rsx_draw_prefix() && !reject_hole.rsx_point_bridge());
        run(b,5,true,false,false,true,false,true,false,true);
        if(!subset){
            run(b,4,true,false,false,true,false,true,false,true,true);
            for(const auto wrong_draw:{0x08000010u,0x06000010u,0x07000011u})
                run(b,4,true,false,false,true,false,true,false,true,false,wrong_draw);
        }
    }
    if(argc>=6){
        std::ifstream ref(argv[5],std::ios::binary);CHECK(ref);
        triangle_strip_reference.assign(std::istreambuf_iterator<char>(ref),{});
        CHECK(triangle_strip_reference.size()==1280u*720u*4u);
        Lv2Process reject_hole;
        CHECK(!reject_hole.enable_rsx_draw_prefix(render_rsx_points,render_rsx_stippled_horizontal_lines,render_rsx_wide_line_strip,render_rsx_smooth_line_loop,nullptr,render_rsx_triangle_strip));
        CHECK(!reject_hole.rsx_draw_prefix() && !reject_hole.rsx_point_bridge());
        run(b,6,true,false,false,true,false,true,false,true,false,0,true);
        if(!subset){
            run(b,5,true,false,false,true,false,true,false,true,false,0,true,true);
            for(const auto wrong_draw:{0x08000018u,0x06000018u,0x07000019u})
                run(b,5,true,false,false,true,false,true,false,true,false,wrong_draw,true);
        }
    }
    if(argc>=7){
        std::ifstream ref(argv[6],std::ios::binary);CHECK(ref);
        triangle_fan_reference.assign(std::istreambuf_iterator<char>(ref),{});
        CHECK(triangle_fan_reference.size()==1280u*720u*4u);
        Lv2Process reject_hole;
        CHECK(!reject_hole.enable_rsx_draw_prefix(render_rsx_points,render_rsx_stippled_horizontal_lines,render_rsx_wide_line_strip,render_rsx_smooth_line_loop,render_rsx_triangle_list,nullptr,render_rsx_triangle_fan));
        CHECK(!reject_hole.rsx_draw_prefix() && !reject_hole.rsx_point_bridge());
        run(b,7,true,false,false,true,false,true,false,true,false,0,true,false,true);
        if(!subset || argc==8)run(b,6,true,false,false,true,false,true,false,true,false,0,true,false,true,true);
        if(!subset)for(const auto wrong_draw:{0x08000020u,0x06000020u,0x07000021u})
            run(b,6,true,false,false,true,false,true,false,true,false,wrong_draw,true,false,true);
    }
    if(argc>=8){
        std::ifstream ref(argv[7],std::ios::binary);CHECK(ref);
        quad_strip_reference.assign(std::istreambuf_iterator<char>(ref),{});
        CHECK(quad_strip_reference.size()==1280u*720u*4u);
        Lv2Process reject_hole;
        CHECK(!reject_hole.enable_rsx_draw_prefix(render_rsx_points,render_rsx_stippled_horizontal_lines,render_rsx_wide_line_strip,render_rsx_smooth_line_loop,render_rsx_triangle_list,render_rsx_triangle_strip,nullptr,render_rsx_quad_strip));
        CHECK(!reject_hole.rsx_draw_prefix() && !reject_hole.rsx_point_bridge());
        run(b,8,true,false,false,true,false,true,false,true,false,0,true,false,true,false,true);
        if(!subset || argc<=9)run(b,7,true,false,false,true,false,true,false,true,false,0,true,false,true,false,true,true);
        if(!subset || argc==8)for(const auto wrong_draw:{0x08000028u,0x06000028u,0x07000029u})
            run(b,7,true,false,false,true,false,true,false,true,false,wrong_draw,true,false,true,false,true);
    }
    if(argc>=9){
        std::ifstream ref(argv[8],std::ios::binary);CHECK(ref);
        quads_reference.assign(std::istreambuf_iterator<char>(ref),{});
        CHECK(quads_reference.size()==1280u*720u*4u);
        Lv2Process reject_hole;
        CHECK(!reject_hole.enable_rsx_draw_prefix(render_rsx_points,render_rsx_stippled_horizontal_lines,render_rsx_wide_line_strip,render_rsx_smooth_line_loop,render_rsx_triangle_list,render_rsx_triangle_strip,render_rsx_triangle_fan,nullptr,render_rsx_quads));
        CHECK(!reject_hole.rsx_draw_prefix() && !reject_hole.rsx_point_bridge());
        run(b,9,true,false,false,true,false,true,false,true,false,0,true,false,true,false,true,false,true);
        run(b,8,true,false,false,true,false,true,false,true,false,0,true,false,true,false,true,false,true,true);
        if(!subset || argc==9)for(const auto wrong_draw:{0x08000030u,0x06000030u,0x07000031u})
            run(b,8,true,false,false,true,false,true,false,true,false,wrong_draw,true,false,true,false,true,false,true);
    }
    if(argc==10){
        std::ifstream ref(argv[9],std::ios::binary);CHECK(ref);
        polygon_fill_reference.assign(std::istreambuf_iterator<char>(ref),{});
        CHECK(polygon_fill_reference.size()==1280u*720u*4u);
        Lv2Process reject_hole;
        CHECK(!reject_hole.enable_rsx_draw_prefix(render_rsx_points,render_rsx_stippled_horizontal_lines,render_rsx_wide_line_strip,render_rsx_smooth_line_loop,render_rsx_triangle_list,render_rsx_triangle_strip,render_rsx_triangle_fan,render_rsx_quad_strip,nullptr,render_rsx_polygon_fill));
        CHECK(!reject_hole.rsx_draw_prefix() && !reject_hole.rsx_point_bridge());
        run(b,10,true,false,false,true,false,true,false,true,false,0,true,false,true,false,true,false,true,false,true);
        run(b,9,true,false,false,true,false,true,false,true,false,0,true,false,true,false,true,false,true,false,true,true);
        for(const auto wrong_draw:{0x0600004eu,0x0400004eu,0x0500004fu})
            run(b,9,true,false,false,true,false,true,false,true,false,wrong_draw,true,false,true,false,true,false,true,false,true);
        run(b,9,true,false,false,true,false,true,false,true,false,0,true,false,true,false,true,false,true,false,true,false,0x1b01u);
    }
    std::cout<<"public original draw-prefix checks="<<checks<<"\n";
}
