#ifndef RSXSEED_HEADLESS_HPP
#define RSXSEED_HEADLESS_HPP

#include "rsxseed/fifo.hpp"
#include <array>
#include <iosfwd>
#include <optional>

namespace rsxseed {

// Host-owned, tightly packed 8-bit RGBA, upper-left origin. No guest addresses.
class RgbaSurface {
public:
    using Pixel = std::array<std::uint8_t, 4>;
    static constexpr std::uint32_t max_extent = 4096;
    RgbaSurface(std::uint32_t width, std::uint32_t height);
    std::uint32_t width() const noexcept { return width_; }
    std::uint32_t height() const noexcept { return height_; }
    std::uint64_t pixel_count() const noexcept { return pixels_.size(); }
    Pixel at(std::uint32_t x, std::uint32_t y) const;
    void clear(Pixel rgba, unsigned mask) noexcept;
    // P6: RGB only, no alpha. This export is not a guest flip.
    bool write_ppm(std::ostream& out) const;
private:
    std::uint32_t width_, height_;
    std::vector<Pixel> pixels_;
};

class HeadlessSink final : public MethodSink {
public:
    explicit HeadlessSink(RgbaSurface& surface, std::uint64_t pixel_budget = 256'000'000);
    WriteResult write(const Method& w) override;
    std::optional<std::uint32_t> reference() const noexcept { return ref_; }
    std::uint64_t pixels_cleared() const noexcept { return cleared_; }
private:
    RgbaSurface& surface_;
    std::uint64_t budget_;
    std::uint64_t cleared_ = 0;
    RgbaSurface::Pixel color_{};
    bool color_set_ = false;
    std::optional<std::uint32_t> ref_;
};

} // namespace rsxseed
#endif
