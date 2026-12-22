#pragma once
#include "raster_seed/raster.hpp"
#include "rsxseed/fifo.hpp"
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace depth_ref {
// Synthetic 4x4 buffers: no console address, byte layout, alignment or surface format.
using Pixel=raster_seed::Rgba8;
using Color=std::array<Pixel,16>;
using Samples=std::array<std::uint16_t,16>;
enum class Compare : unsigned { never, less, equal, lequal, greater, notequal, gequal, always };
struct Settings { bool test, write; Compare compare; };
struct Primitive {
    std::array<raster_seed::Vertex,3> vertices;
    raster_seed::Rect scissor;
    std::uint16_t reference_z; // fixture input, constant per triangle, not guest vertex extraction
};
struct Step { std::vector<std::uint8_t> methods_be; std::optional<Primitive> draw; };
struct Submission { Settings settings; Primitive triangle; };
struct Result {
    std::string error; std::optional<Color> color; std::optional<Samples> depth;
    std::vector<Submission> draws;
    unsigned clears=0, candidates=0, passed=0;
    explicit operator bool() const noexcept { return error.empty(); }
};
Result run(const std::vector<Step>& steps);
}
