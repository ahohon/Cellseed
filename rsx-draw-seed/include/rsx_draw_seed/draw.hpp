#ifndef RSX_DRAW_SEED_DRAW_HPP
#define RSX_DRAW_SEED_DRAW_HPP

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "raster_seed/raster.hpp"
#include "rsxseed/fifo.hpp"

namespace rsx_draw_seed {

struct Options {
    std::uint32_t width = 4;
    std::uint32_t height = 4;
    raster_seed::Rect viewport{0,0,4,4};
    raster_seed::Rect scissor{0,0,4,4};
    raster_seed::Rgba8 ink{0x2d,0xc0,0xfa,0xff};
    raster_seed::Rgba8 background{0,0,0,0};
    std::uint32_t vertex_budget = 4096;
    std::uint64_t sample_budget = 64 * 1024 * 1024;
    rsxseed::FifoConfig fifo{};
    bool attribute1_float2 = false; // opt-in fixture shader input, no implied RSX semantic
};

// Exclusive vertex index and effective software scissor, captured at each
// validated END. A failed experiment publishes no submission metadata.
struct Scope { std::size_t end; raster_seed::Rect scissor; };

struct Attribute2 { std::int32_t a,b; }; // decoded exact signed Q8

struct Result {
    rsxseed::FifoResult fifo{};
    std::string error; // When nonempty, never exposes a partially rendered image.
    // Published only after a complete, validated capture successfully renders.
    std::vector<raster_seed::Vertex> decoded_vertices;
    std::vector<Scope> scopes;
    std::vector<Attribute2> attribute1;
    std::vector<raster_seed::Rgba8> pixels;
    std::size_t primitives = 0, vertices = 0;
    std::uint64_t samples_examined = 0, samples_covered = 0;
    explicit operator bool() const noexcept { return error.empty(); }
};

// Only one 0-based local vertex snapshot, independent from the FIFO snapshot.
// Not guest DMA, vertex-shader execution, or hardware draw emulation.
Result experiment(const std::vector<std::uint8_t>& fifo_be,
                  std::span<const std::uint8_t> vertex_words_be, const Options& opt = {});

} // namespace rsx_draw_seed

#endif
