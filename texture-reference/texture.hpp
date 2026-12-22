#pragma once
#include "raster_seed/raster.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace texture_ref {
using Pixel=raster_seed::Rgba8;
using Bytes=std::vector<std::uint8_t>;
class Texture {
    unsigned width_,height_;
    std::vector<Pixel> texels_; // canonical RGBA8 copy; no guest address references
    Texture(unsigned w,unsigned h,std::vector<Pixel> data);
public:
    // Throws std::invalid_argument on unsupported/malformed state or missing bytes.
    static Texture decode(const Bytes& fifo,std::span<const std::uint8_t> linear_texels);
    unsigned width() const { return width_; }
    unsigned height() const { return height_; }
    std::span<const Pixel> texels() const { return texels_; }
    Pixel nearest(std::int32_t u_q16,std::int32_t v_q16) const;
};
}
