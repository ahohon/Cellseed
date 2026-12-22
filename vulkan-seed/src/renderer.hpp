#pragma once
#include "raster_seed/raster.hpp"
#include <array>
#include <span>
#include <string>
namespace vulkan_seed {
struct Frame {
    std::array<raster_seed::Rgba8,16> pixels;
    std::string device;
    bool software_cpu, coherent;
};
struct Triangle {
    std::array<raster_seed::Vertex,3> vertices;
    raster_seed::Rect scissor;
    std::uint16_t reference_z=0; // synthetic depth reference only
};
struct TextureFixture {
    unsigned width,height;
    std::span<const raster_seed::Rgba8> texels; // canonical row-major RGBA8
    std::array<std::array<std::int32_t,2>,3> uv_q8;
    std::span<const std::uint32_t> vertex_constants{}; // optional raw 4x float4 matrix
    std::span<const std::uint32_t> vertex_color_words{}; // optional 3 packed Q8 source RGBA words, separately bound
};
Frame render_textured_triangle(const Triangle& draw, const TextureFixture& texture, bool require_cpu,
                              const char* texture_vert, const char* texture_frag);
struct DepthFixture {
    bool test, write;
    unsigned compare; // 0..7: never, less, equal, lequal, greater, notequal, gequal, always
};
struct CombinedDraw {
    Triangle geometry;
    std::array<std::array<std::int32_t,2>,3> uv_q8;
    DepthFixture depth;
};
// Two draws, one initial depth/color clear and a single immutable texture.
// Uses only each CombinedDraw's UVs (no independent host rectangle override).
Frame render_combined_pair(const std::array<CombinedDraw,2>& draws,
                          unsigned tw,unsigned th,std::span<const raster_seed::Rgba8> texels,
                          bool require_cpu,const char* texture_vert,const char* texture_frag);
// Single readback, homogeneous pipeline state, D32_SFLOAT attachment cleared to 1.
Frame render_depth_draws(std::span<const Triangle> draws, DepthFixture state, bool require_cpu,
                         const char* vert, const char* frag);
// Ordered draws in a single 4x4 offscreen pass; one dynamic scissor per triangle.
Frame render_draws(std::span<const Triangle> draws, bool require_cpu, const char* vert, const char* frag);
// One 4x4 RGBA8 drawing; input in the common Q8 coordinate convention.
Frame render(const std::array<raster_seed::Vertex,3>& positions,
             bool require_cpu, const char* vert, const char* frag);
}
