#pragma once
#include "rsxtest_diffuse_exact.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
namespace cellseed::rsx_ideal_draw {
using Bytes=std::span<const std::uint8_t>;
using MutableBytes=std::span<std::uint8_t>;
enum class Model { disabled, separate_rne_ieee_tiny, fused_rne_ieee_tiny };
enum class State { disabled, smooth_cull_off_less_write_no_blend_alpha_logic_stencil };
enum class TextureState { disabled, argb8_linear_clamp_edge_normalized_single_mip_identity };
struct Attribute {Bytes bytes; unsigned stride=0, components=0;};
struct Rect {unsigned x=0,y=0,width=0,height=0;};
struct Draw {
 Model model=Model::disabled;
 State state=State::disabled;
 unsigned vertex_count=0;
 // Optional diagnostic only: capture every Nth passing fragment (N>=32), max 8192.
 unsigned probe_stride=0;
 Attribute position,normal,uv;
 Bytes indices_be_u16,vertex_program,fragment_program,texture_argb8;
 rsxtest_vp_exact::Bank constants{};
 Rect viewport{},scissor{};
 TextureState texture_state=TextureState::disabled;
 unsigned texture_width=0,texture_height=0,texture_pitch=0;
};
struct Attachment {
 MutableBytes xrgb_be,z24s8_be;
 unsigned width=0,height=0,color_pitch=0,depth_pitch=0;
};
enum class Stage { complete, preflight, vertex, geometry, fragment, quota, allocation };
struct Probe {std::uint64_t ordinal;unsigned triangle,x,y,z24;std::array<std::uint32_t,9> interpolants;std::array<std::uint32_t,4> rgba;bool tiny;};
struct Result {
 bool success=false,uncalibrated=false;
 Stage stage=Stage::preflight;
 unsigned operation=0,slot=0;
 const char* reason="not evaluated";
 std::vector<Probe> probes;
 std::uint64_t triangles=0,candidate_samples=0,covered_samples=0,depth_passes=0,depth_ties=0,fp_calls=0,tiny_calls=0;
};
/// Optional explicit mathematical reference only. Strong guarantee on refusal:
/// all attachment bytes unchanged. Inputs borrowed, no I/O, no guest Memory.
Result render(const Draw&,Attachment) noexcept;
}
