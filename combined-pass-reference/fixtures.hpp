#pragma once
#include "pass.hpp"
#include "../textured-triangle-reference/fixtures.hpp"
#include "../depth-reference/fixtures.hpp"
namespace combined_fixture {
using namespace combined_ref;
using textured_fixture::append;
using Compare=depth_ref::Compare;
enum class Case { far_near,near_far,equal_less,equal_lequal,no_depth_write,disabled,scissored,transparent };
constexpr std::array cases{Case::far_near,Case::near_far,Case::equal_less,Case::equal_lequal,
                           Case::no_depth_write,Case::disabled,Case::scissored,Case::transparent};
constexpr const char* names[]{"far-near","near-far","equal-less","equal-lequal","write-mask","test-off","scissor","transparent"};
struct Inputs { Bytes fifo,vertices,texture; std::array<std::uint16_t,2> z; };
inline Inputs inputs(Case c) {
    using namespace texture_fixture;
    auto fifo=parameters();append(fifo,depth_fixture::clear());
    const bool reverse=c==Case::near_far || c==Case::no_depth_write || c==Case::transparent;
    std::array<unsigned,2> order{unsigned(reverse),unsigned(!reverse)};
    Bytes verts;
    for(unsigned b=0;b<2;++b) {
        auto [ignore,bank]=cellseed_guest_fixture::capture(b!=0);
        constexpr unsigned one=0x3f800000u,quarter=0x3e800000u;
        append(bank,b ? words({one,one,quarter,one,one,0}) : words({0,0,one,0,0,one}));
        append(verts,bank);
    }
    const bool equal=c==Case::equal_less || c==Case::equal_lequal;
    std::array<std::uint16_t,2> z{};
    for(unsigned i=0;i<2;++i){
        const unsigned b=order[i],base=72*b;
        z[i]=b && !equal ? 16384 : 49152;
        if(!i) append(fifo,depth_fixture::settings(Compare::less,c!=Case::no_depth_write));
        else if(c==Case::equal_lequal)append(fifo,words({0x00040a6c,0x203}));
        else if(c==Case::no_depth_write)append(fifo,words({0x00040a70,1}));
        else if(c==Case::disabled)append(fifo,words({0x00040a6c,0x200,0x00040a74,0}));
        append(fifo,words({0x00041740,0x1042,0x00041680,base,0x00041744,0x822,0x00041684,base+48,
                           0x400c1714,0,0,0,0x000808c0,
                           b && c==Case::scissored ? 0x00010002u : 0x00040000u,
                           b && c==Case::scissored ? 0x00020000u : 0x00040000u,
                           0x00041808,5,0x00041814,0x02000000,0x00041808,0}));
    }
    auto texture=memory(); // a completely transparent texel must still update depth
    if(c==Case::transparent)std::fill(texture.begin()+20,texture.begin()+24,0);
    using textured_fixture::ppu_copy;
    return {ppu_copy(fifo),ppu_copy(verts),ppu_copy(texture),z};
}

struct Oracle {Image color;depth_ref::Samples depth;};
inline Oracle expected(Case c) {
    // Explicit spatial masks and texel labels, independent of edge/UV interpolation.
    constexpr std::array<int,16> a{0,0,1,-1,0,0,-1,-1,2,-1,-1,-1,-1,-1,-1,-1};
    constexpr std::array<int,16> b{-1,3,3,2,-1,3,3,-1,-1,1,-1,-1,-1,-1,-1,-1};
    const bool b_wins=c!=Case::equal_less && c!=Case::no_depth_write;
    const bool equal=c==Case::equal_less || c==Case::equal_lequal;
    Oracle out{};out.depth.fill(65535);
    for(unsigned i=0;i<16;++i){
        const bool ca=a[i]>=0;
        const bool cb=b[i]>=0 && (c!=Case::scissored || i==2 || i==6);
        if(!ca && !cb)continue;
        const bool winner_b=cb && (!ca || b_wins);
        const auto texel=winner_b?b[i]:a[i];
        out.color[i]=(texel==3 && c==Case::transparent) ? Pixel{} : texture_fixture::golden[texel];
        if(c==Case::disabled || c==Case::no_depth_write)out.depth[i]=ca ? 49152 : 65535;
        else out.depth[i]=winner_b && !equal ? 16384 : 49152;
    }
    return out;
}
}
