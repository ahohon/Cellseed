#pragma once
#include "triangle.hpp"
#include "guest_capture.hpp"
#include "../texture-reference/fixtures.hpp"
namespace textured_fixture {
using namespace textured_ref;
struct Inputs { Bytes fifo,vertices,texture; };
inline void append(Bytes& dest,const Bytes& src){ dest.insert(dest.end(),src.begin(),src.end()); }
inline Bytes ppu_copy(const Bytes& src) {
    using namespace cellseed_guest_fixture;
    CHECK(!src.empty() && src.size()<=512 && src.size()%4==0);
    constexpr unsigned from=0x100,to=0x400;
    constexpr std::array path{0x7ca903a6u,0x80e30000u,0x90e40000u,0x38630004u,0x38840004u,0x4200fff0u,0x44000002u};
    cellseed::Memory m(0x800);
    install(m,code_at,path);m.copy(from,src);poison(m,to,src.size());
    cellseed::Ppu ppu;ppu.pc=code_at;ppu.gpr[3]=from;ppu.gpr[4]=to;ppu.gpr[5]=src.size()/4;
    const auto retired=2+5*ppu.gpr[5];const auto stop=ppu.run(m,retired+1);
    CHECK(stop.reason==cellseed::Stop::syscall && stop.pc==code_at+24 && stop.retired==retired);
    auto dest=window(m,to,src.size());CHECK(dest==src);return dest;
}
enum class Variant { original, reversed_uv, clipped, clamp, moved };
inline Inputs inputs(Variant mode) {
    using texture_fixture::words;
    auto geom=cellseed_guest_fixture::capture(mode==Variant::moved);
    auto fifo=texture_fixture::parameters(); // unit zero texture state preamble
    if(mode==Variant::clipped)append(fifo,words({0x000808c0,0x00020001,0x00020000}));
    append(fifo,words({0x00041744,0x00000822,0x00041684,48}));
    append(fifo,geom.commands);
    constexpr unsigned one=0x3f800000u,lo=0xbf000000u,hi=0x3fc00000u;
    if(mode==Variant::reversed_uv)append(geom.vertices,words({one,one,0,one,one,0}));
    else if(mode==Variant::clamp)append(geom.vertices,words({lo,lo,hi,lo,lo,hi}));
    else append(geom.vertices,words({0,0,one,0,0,one}));
    return {ppu_copy(fifo),ppu_copy(geom.vertices),ppu_copy(texture_fixture::memory())};
}
constexpr int skip=-1;
inline Image expected(Variant mode) {
    // Explicit 4x4 pixel oracles. -1 is the transparent background, not a texel.
    std::array<int,16> ids{};
    switch(mode){
    case Variant::original:case Variant::clamp:ids={0,0,1,-1,0,0,-1,-1,2,-1,-1,-1,-1,-1,-1,-1};break;
    case Variant::reversed_uv:ids={3,3,2,-1,3,3,-1,-1,1,-1,-1,-1,-1,-1,-1,-1};break;
    case Variant::clipped:ids={-1,0,1,-1,-1,0,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};break;
    case Variant::moved:ids={-1,0,1,1,-1,0,1,-1,-1,2,-1,-1,-1,-1,-1,-1};break;
    }
    Image out{};for(unsigned i=0;i<16;++i)if(ids[i]!=skip)out[i]=texture_fixture::golden[ids[i]];return out;
}
}
