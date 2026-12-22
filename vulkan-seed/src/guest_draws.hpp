#pragma once
#include "renderer.hpp"
#include "rsx_draw_seed/draw.hpp"
#include <stdexcept>
#include <vector>

namespace vulkan_seed {
// Explicit bridge for the synthetic 4x4, fixed-viewport, transparent clear
// renderer. No fallback to a full rectangle if replay did not publish scopes.
inline std::vector<Triangle> guest_draws(const rsx_draw_seed::Result& result,
                                         const rsx_draw_seed::Options& opt) {
    if (!result || result.scopes.empty() || result.primitives != result.scopes.size() ||
        result.vertices != result.decoded_vertices.size() || result.vertices > 65536)
        throw std::invalid_argument("missing or rejected guest draw state");
    const auto viewport=opt.viewport;
    if (opt.width!=4 || opt.height!=4 || viewport.x!=0 || viewport.y!=0 ||
        viewport.width!=4 || viewport.height!=4 || opt.background!=raster_seed::Rgba8{})
        throw std::invalid_argument("guest Vulkan fixture requires full 4x4 viewport and transparent clear");
    std::vector<Triangle> draws;
    draws.reserve(result.vertices/3);
    std::size_t i=0;
    for (const auto& scope : result.scopes) {
        if (scope.end<=i || scope.end>result.vertices || (scope.end-i)%3!=0)
            throw std::invalid_argument("invalid guest draw scope boundary");
        for (; i<scope.end; i+=3)
            draws.push_back({{result.decoded_vertices[i],result.decoded_vertices[i+1],
                              result.decoded_vertices[i+2]},scope.scissor});
    }
    if (i!=result.vertices) throw std::invalid_argument("guest vertices missing draw state");
    return draws;
}
}
