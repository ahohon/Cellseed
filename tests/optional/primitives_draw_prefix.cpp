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
#define CHECK(b) do{++checks;if(!(b)){std::cerr<<__LINE__<<": " #b "\n";std::abort();}}while(false)
// Separate analytic oracle from the independent old host-reference probes:
// known observed four 5x5 point footprints, two integer-centered horizontal
// 128-column lines and actual captured vertex color gradients.
// No renderer logic or output used to construct the expectation.
std::uint32_t color_oracle(unsigned x,unsigned y,unsigned scopes){
    if((y>=663&&y<=667)||(y>=555&&y<=559)){
        const bool upper=y>=663;
        if(x>=61&&x<=65)return upper?0x0000ff00u:0x00ff0000u;
        if(x>=189&&x<=193)return upper?0x000000ffu:0u;
    }
    if(scopes==2 && (y==665||y==557) && x>=256&&x<384){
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
bool reject_points(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(render_rsx_points(d,a,z));a[0]^=255;return false;
}
bool reject_lines(const RsxPointDraw& d,std::span<std::uint8_t> a,std::span<std::uint8_t> z) noexcept {
    CHECK(render_rsx_stippled_horizontal_lines(d,a,z));z[0]^=255;return false;
}
void run(const std::vector<std::uint8_t>& b,unsigned expected,bool prefix,bool fail_first=false,bool fail_second=false){
    Memory m(1u<<25);auto e=load_elf(b,m,{false,true});CHECK(e && e.tls);
    Ppu p;p.pc=e.entry;p.gpr[2]=e.toc;p.gpr[11]=e.environment;p.gpr[7]=CellTls::thread;
    p.gpr[8]=e.tls->va;p.gpr[9]=e.tls->filesz;p.gpr[10]=e.tls->memsz;
    Lv2Process proc(e.tls);
    CHECK(prefix?proc.enable_rsx_draw_prefix(fail_first?reject_points:render_rsx_points,fail_second?reject_lines:render_rsx_stippled_horizontal_lines):
                 proc.enable_rsx_point_bridge(render_rsx_points));
    CHECK(proc.imports().bind(b,m,true).empty());CHECK(m.map_main_stack());
    p.gpr[1]=Memory::initial_sp;p.gpr[12]=0x100000;
    const std::array<std::string_view,1> args{"primitives.ppu.elf"};
    CHECK(install_entry_arguments(p,m,args,{}));
    constexpr U a=0xc0000000,z=0xc0708000,words=1280*720;
    std::vector<std::uint32_t> before;U total=0;Lv2Result r{};
    unsigned seen=0;
    const auto exact=[&](unsigned n){
        unsigned lit=0;
        for(unsigned y=0;y<720;++y)for(unsigned x=0;x<1280;++x){
            const auto expected_pixel=color_oracle(x,y,n);
            const auto drawn=expected_pixel!=0x40404040;
            lit+=drawn;
            const U pos=4*(static_cast<U>(y)*1280+x);
            CHECK(m.read(a+pos,4)==expected_pixel);
            CHECK(m.read(z+pos,4)==(drawn?0u:0xffffff00u));
        }
        CHECK(lit==(n==1?100u:184u));
        std::cout<<"prefix="<<n<<" A/Z exact words="<<words*2<<" colored="<<lit<<" GET=0x"<<std::hex<<m.read(0x60100044,4)<<std::dec<<"\n";
    };
    while(total<100000){
        if(p.pc==0x13dc0 && proc.gcm_first_segment() && m.read(0x60100040,4)==0x1000){
            CHECK(before.empty() && m.read(0x60100044,4)==0x1000);
            CHECK(m.data_prefix(a,words*4,false)==words*4 && m.data_prefix(z,words*4,false)==words*4);
            before.reserve(static_cast<std::size_t>(words*2));
            for(U base:{a,z})for(U i=0;i<words;++i)before.push_back(static_cast<std::uint32_t>(m.read(base+4*i,4)));
        }
        r=proc.run(p,m,1);total+=r.cpu.retired;
        if(prefix && proc.rsx_draw_prefix()->committed>seen){
            ++seen;CHECK(proc.rsx_draw_prefix()->committed==seen);
            CHECK(m.read(0x60100040,4)==0x1554);
            CHECK(m.read(0x60100044,4)==(seen==1?0x1238u:0x1278u));
            CHECK(m.read(0x60100048,4)==UINT32_MAX);
            exact(seen);
        }
        if(r.cpu.reason!=Stop::budget)break;
        CHECK(r.cpu.retired==1);
    }
    CHECK(r.cpu.reason==Stop::model_limit && proc.rsx_state_reject() && proc.import_calls()==43 && before.size()==words*2);
    CHECK(seen==expected && proc.rsx_point_bridge()->committed_draws==expected && proc.rsx_fifo_stats().publishes==expected);
    CHECK(m.read(0x60100040,4)==0x1554 && m.read(0x60100044,4)==(expected==2?0x1278u:expected==1?0x1238u:0x1000u));
    CHECK(m.read(0x60100048,4)==UINT32_MAX && proc.flip_waiting()->status_known && !proc.flip_waiting()->done);
    CHECK(!proc.headless_flip());
    if(expected){
        CHECK(proc.rsx_clear_state()->clears==1 && proc.rsx_surface_state()->complete);
        exact(expected); // prior prefix survives after later refusal or unsupported mode
        CHECK(proc.rsx_primitive_state()->point_size==(expected==2?0x3f800000u:0x40a00000u));
        CHECK(proc.rsx_primitive_state()->line_stipple==(expected==2?1u:std::optional<std::uint32_t>{}));
    }else{
        CHECK(!proc.rsx_clear_state()->clears && !proc.rsx_surface_state()->complete);
        std::size_t j=0;for(U base:{a,z})for(U i=0;i<words;++i)CHECK(m.read(base+4*i,4)==before[j++]);
    }
    const auto& reject=*proc.rsx_state_reject();
    if(expected==2){
        CHECK(reject.method==0x1808 && reject.io==0x1298 && reject.value==4);
        CHECK(proc.rsx_draw_prefix()->end[0]==0x1238 && proc.rsx_draw_prefix()->end[1]==0x1278 &&
              proc.rsx_draw_prefix()->mode[0]==1 && proc.rsx_draw_prefix()->mode[1]==2);
    }
    if(fail_first||fail_second)CHECK(proc.rsx_point_bridge()->renderer_refused);
    CHECK(proc.rsx_point_bridge()->renderer_calls==(prefix?(fail_first?1u:2u):0u));
    std::cout<<"original stop retired="<<total<<" imports="<<proc.import_calls()<<" committed_prefixes="<<expected
             <<" reject_io=0x"<<std::hex<<reject.io<<" method=0x"<<reject.method<<" value=0x"<<reject.value<<std::dec<<" no flip/frame\n";
}
int main(int argc,char** argv){
    CHECK(argc==2);std::ifstream in(argv[1],std::ios::binary);CHECK(in);
    std::vector<std::uint8_t> b{std::istreambuf_iterator<char>(in),{}};CHECK(b.size()==196632);
    run(b,2,true);
    run(b,1,true,false,true);
    run(b,0,true,true);
    run(b,0,false);
    std::cout<<"public original draw-prefix checks="<<checks<<"\n";
}
