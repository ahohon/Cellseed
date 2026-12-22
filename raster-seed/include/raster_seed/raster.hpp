#ifndef RASTER_SEED_RASTER_HPP
#define RASTER_SEED_RASTER_HPP

#include <cstddef>
#include <cstdint>
#include <span>

namespace raster_seed {

struct Rgba8 {
    std::uint8_t r, g, b, a;
    friend bool operator==(const Rgba8&, const Rgba8&) = default;
};

struct Target {
    std::span<Rgba8> pixels;
    std::uint32_t width, height;
    std::size_t stride; // pixels, not bytes; first row at pixels[0]
};

struct Rect {
    std::int32_t x, y;
    std::uint32_t width, height;
};

struct Vertex {
    // Orthographic normalized device coordinates, signed Q8. Axis clip:
    // -256..256 inclusive. The implementation accepts -4096..4096 so a
    // triangle can cross the clip boundaries. Positive y points up.
    std::int32_t x, y;
    Rgba8 color;
};

struct Draw {
    std::uint64_t candidates, covered;
};

struct RasterOptions {
    Rect viewport; // integer edges, host upper-left origin
    Rect scissor;  // same coordinate space; set to viewport if not needed
    std::uint64_t candidate_budget = 16'777'216;
};

// One sample at each pixel center, top-left fill, affine per-channel lerp.
// No depth, blending, per-fragment shader, culling or perspective. Throws
// before writing any pixels if arguments or the candidate budget are invalid.
Draw triangle(Target target, Vertex a, Vertex b, Vertex c, RasterOptions options);

} // namespace raster_seed
#endif
