#include "rsxseed/headless.hpp"

#include <algorithm>
#include <ostream>
#include <stdexcept>
#include <string>

namespace rsxseed {
namespace {

std::size_t extent(std::uint32_t width, std::uint32_t height) {
    if (width == 0 || height == 0 || width > RgbaSurface::max_extent || height > RgbaSurface::max_extent)
        throw std::invalid_argument("surface dimensions must be in [1, 4096]");
    return std::size_t{width} * height;
}
}

RgbaSurface::RgbaSurface(std::uint32_t width, std::uint32_t height)
    : width_(width), height_(height), pixels_(extent(width, height), Pixel{}) {}

RgbaSurface::Pixel RgbaSurface::at(std::uint32_t x, std::uint32_t y) const {
    if (x >= width_ || y >= height_) throw std::out_of_range("pixel outside surface");
    return pixels_[std::size_t{y} * width_ + x];
}

void RgbaSurface::clear(Pixel rgba, unsigned mask) noexcept {
    mask &= 0xf;
    if (mask == 0) return;
    if (mask == 0xf) {
        std::fill(pixels_.begin(), pixels_.end(), rgba);
        return;
    }
    for (auto& pixel : pixels_)
        for (std::size_t c = 0; c < rgba.size(); ++c)
            if ((mask >> c) & 1u) pixel[c] = rgba[c];
}

bool RgbaSurface::write_ppm(std::ostream& out) const {
    out << "P6\n" << std::to_string(width_) << ' ' << std::to_string(height_) << "\n255\n";
    // Copy complete rows, rather than doing one ostream operation per pixel.
    std::vector<std::uint8_t> rgb(std::size_t{width_} * 3);
    for (std::uint32_t y = 0; y < height_ && out; ++y) {
        for (std::size_t x = 0; x < width_; ++x) {
            const auto& p = pixels_[std::size_t{y} * width_ + x];
            rgb[3*x] = p[0]; rgb[3*x + 1] = p[1]; rgb[3*x + 2] = p[2];
        }
        out.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    }
    return bool(out);
}

HeadlessSink::HeadlessSink(RgbaSurface& surface, std::uint64_t pixel_budget)
    : surface_(surface), budget_(pixel_budget) {}

WriteResult HeadlessSink::write(const Method& w) {
    if (w.subchannel != 0) return WriteResult::unsupported_method;
    switch (w.offset) {
    case 0x0050: // Keep the CPU-visible reference value for this demo only.
        ref_ = w.value;
        return WriteResult::ok;
    case 0x0100:
        return WriteResult::ok; // Each parameter word of CMD NOP is ignored.
    case 0x1d90:
        // Declared software fixture convention: 0xAARRGGBB -> host RGBA8.
        color_ = {static_cast<std::uint8_t>(w.value >> 16),
                  static_cast<std::uint8_t>(w.value >> 8),
                  static_cast<std::uint8_t>(w.value),
                  static_cast<std::uint8_t>(w.value >> 24)};
        color_set_ = true;
        return WriteResult::ok;
    case 0x1d94: {
        // Reject depth/stencil or undocumented flag bits. Do not silently drop work.
        if (w.value & ~0xf0u) return WriteResult::unsupported_value;
        if (w.value == 0) return WriteResult::ok;
        if (!color_set_) return WriteResult::unsupported_value;
        const auto cells = surface_.pixel_count();
        if (cells > budget_ - cleared_) return WriteResult::work_limit;
        surface_.clear(color_, w.value >> 4);
        cleared_ += cells;
        return WriteResult::ok;
    }
    default:
        return WriteResult::unsupported_method;
    }
}

} // namespace rsxseed
