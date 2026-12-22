#pragma once
#include "depth.hpp"
#include "guest_capture.hpp"
#include <initializer_list>

namespace depth_fixture {
using namespace depth_ref;
using Bytes=std::vector<std::uint8_t>;
inline void be(Bytes& b, std::uint32_t value) {
    for (unsigned shift : {24u,16u,8u,0u}) b.push_back(static_cast<std::uint8_t>(value>>shift));
}
inline Bytes words(std::initializer_list<std::uint32_t> values) {
    Bytes b; for (auto v:values) be(b,v); return b;
}
// A real homebrew PPU loop copies words into a guarded guest output window.
// The harness replays that bounded snapshot; this is not emulated MMIO/DMA.
inline Bytes via_ppu(const Bytes& input) {
    using namespace cellseed_guest_fixture;
    CHECK(!input.empty() && input.size()%4==0 && input.size()<=128);
    cellseed::Memory m(1024);
    constexpr std::array code{0x7ca903a6u,0x80e30000u,0x90e40000u,0x38630004u,
                              0x38840004u,0x4200fff0u,0x44000002u};
    install(m,code_at,code);
    m.copy(fifo_source,input); poison(m,fifo_destination,input.size());
    cellseed::Ppu ppu;
    ppu.pc=code_at; ppu.gpr[3]=fifo_source; ppu.gpr[4]=fifo_destination;
    ppu.gpr[5]=input.size()/4;
    const auto retired=2+5*ppu.gpr[5];
    const auto r=ppu.run(m,retired+1);
    CHECK(r.reason==cellseed::Stop::syscall && r.pc==code_at+24 && r.retired==retired);
    auto output=window(m,fifo_destination,input.size());
    CHECK(output==input);
    return output;
}
inline Bytes clear() { return via_ppu(words({0x00041d8c,0xffffff00u,0x00041d94,1,0x00040100,0})); }
inline Bytes settings(Compare c,bool write=true,bool test=true) {
    return via_ppu(words({0x00040a6c,0x200+static_cast<unsigned>(c),0x00040a70,write,0x00040a74,test}));
}
constexpr Pixel red{255,0,0,255}, green{0,255,0,255}, blue{0,0,255,255};
inline Primitive triangle(bool moved,Pixel color,std::uint16_t depth) {
    using namespace cellseed_guest_fixture;
    auto [cmd,bytes]=capture(moved);
    rsx_draw_seed::Options opt{};
    opt.ink=color; opt.fifo={fifo_destination,fifo_destination,14};
    const auto decoded=rsx_draw_seed::experiment(cmd,bytes,opt);
    CHECK(decoded && decoded.scopes.size()==1 && decoded.scopes[0].end==3);
    const auto& v=decoded.decoded_vertices;
    return {{{v[0],v[1],v[2]}},decoded.scopes[0].scissor,depth};
}
}
