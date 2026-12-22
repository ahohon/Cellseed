#pragma once
#include "cellseed/rsx_point_renderer.hpp"
namespace cellseed {
// Bounded software renderer for the agreed private pitched BE transaction
// interface. No guest-memory access or writes; false leaves both buffers
// unchanged. Install only through the opt-in renderer callback.
bool render_rsx_points(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                       std::span<std::uint8_t> depth_be) noexcept;
// Optional reference-only original LINES path. Same snapshot ABI; not
// installed in the live POINTS consumer. Bounded measured host profile.
bool render_rsx_stippled_horizontal_lines(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                                         std::span<std::uint8_t> depth_be) noexcept;
}
