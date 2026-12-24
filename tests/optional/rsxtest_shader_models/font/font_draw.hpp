#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>
namespace cellseed::rsx_ideal_font {
using Bytes=std::span<const std::uint8_t>;
using MutableBytes=std::span<std::uint8_t>;
enum class Model { disabled, ideal_rne_zero_temps_linear_magnify_binary_alpha };
struct Rect {unsigned x=0,y=0,width=0,height=0;};
struct Draw {
 Model model=Model::disabled;
 // Explicit validated state word profile, no default inference:
 // F32x3 position (implicit w=1), F32x4 color, F32x2 UV,
 // independent rectilinear QUADS, XRGB full RGB mask, depth test OFF, blend SRC_ALPHA/ONE_MINUS_SRC_ALPHA ADD, logic OFF.
 unsigned count=0;
 Bytes vp,fp,position_f32be,color_f32be,uv_f32be,atlas_b8;
 Rect viewport,scissor;
};
struct Attachment {MutableBytes xrgb_be,z24s8_be;unsigned width=0,height=0,color_pitch=0,depth_pitch=0;};
struct Probe {unsigned quad,x,y,u,v,sample,mask;std::array<std::uint32_t,4> rgba;bool foreground;std::array<std::uint8_t,3> rgb;};
struct Result {bool success=false,uncalibrated=false;const char* reason="not evaluated";unsigned quads=0,covered=0,transparent=0,foreground=0,changed=0;std::vector<Probe> probes;};
Result render(const Draw&,Attachment) noexcept;
}
