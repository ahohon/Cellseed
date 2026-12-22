#pragma once
#include "files.hpp"
#include "../textured-triangle-reference/fixtures.hpp"
namespace stream_fixture {
using namespace vp_stream;
using texture_fixture::words;
using textured_fixture::append;
inline Bytes draw(){return words({0x41808,5,0x41814,0x02000000,0x41808,0});}
inline Bytes select(unsigned slot){return words({0x41ea0,slot});}
inline Bytes upload(unsigned slot,const Bytes& raw){
    if(raw.empty()||raw.size()>128||raw.size()%16)throw std::invalid_argument("invalid fixture program");
    auto b=words({0x81e9c,slot,slot,static_cast<std::uint32_t>((raw.size()/4<<18)|0xb80u)});
    append(b,raw);append(b,words({0x41ff0,3,0x41ff4,0x4020,0x41ef8,0x20ffff}));return b;
}
struct Sample {Bytes state,vertices,texture;};
inline Sample resources(){
    auto d=textured_fixture::inputs(textured_fixture::Variant::original);
    const auto suffix=draw();CHECK(d.fifo.size()>suffix.size() && std::equal(suffix.rbegin(),suffix.rend(),d.fifo.rbegin()));
    d.fifo.resize(d.fifo.size()-suffix.size());
    return {d.fifo,d.vertices,d.texture};
}
inline Bytes commands(const Sample& r,const Bytes& plain,const Bytes& bound,const Bytes& swap,bool alternate=false){
    auto b=r.state;
    const auto push=[&](const Bytes& part){append(b,part);};
    push(upload(0,plain));push(draw());push(draw()); // A twice, no state writes in between
    push(upload(4,bound));push(draw());              // resident B
    push(select(alternate?4:0));push(draw());        // only this start-slot word differs in alternate
    push(select(4));push(draw());
    push(upload(0,swap));push(draw());push(draw());  // overwrite slot A, do not reuse old module
    return b;
}
inline Bytes reuploads(const Sample& r,const Bytes& a,const Bytes& swap){
    auto b=r.state;
    const auto put=[&](unsigned slot,const Bytes& raw){append(b,upload(slot,raw));append(b,draw());};
    put(0,a);put(4,a);put(0,swap);put(0,a);return b;
}
inline Bytes ppu_window(const Bytes& src){
    using namespace cellseed_guest_fixture;
    CHECK(!src.empty() && src.size()<=fifo_cap && src.size()%4==0);
    constexpr unsigned from=0x200,to=0x1400;
    constexpr std::array code{0x7ca903a6u,0x80e30000u,0x90e40000u,0x38630004u,0x38840004u,0x4200fff0u,0x44000002u};
    cellseed::Memory m(0x2500);install(m,code_at,code);m.copy(from,src);poison(m,to,src.size());
    cellseed::Ppu ppu;ppu.pc=code_at;ppu.gpr[3]=from;ppu.gpr[4]=to;ppu.gpr[5]=src.size()/4;
    const auto steps=2+5*ppu.gpr[5];const auto stop=ppu.run(m,steps+1);
    CHECK(stop.reason==cellseed::Stop::syscall && stop.pc==code_at+24 && stop.retired==steps);
    auto b=window(m,to,src.size());CHECK(b==src);return b;
}
}
