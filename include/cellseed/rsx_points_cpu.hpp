#pragma once
#include "cellseed/rsx_point_renderer.hpp"
namespace cellseed {
// Bounded software renderer for the agreed private pitched BE transaction
// interface. No guest-memory access or writes; false leaves both buffers
// unchanged. Install only through the opt-in renderer callback.
bool render_rsx_owned_texture_list(const RsxPointDraw&,std::span<std::uint8_t>,std::span<std::uint8_t>) noexcept;
bool render_rsx_owned_triangle_list(const RsxPointDraw&,std::span<std::uint8_t>,std::span<std::uint8_t>) noexcept;
bool render_rsx_points(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                       std::span<std::uint8_t> depth_be) noexcept;
// Optional reference-only original LINES path. Same snapshot ABI; not
// installed in the live POINTS consumer. Bounded measured host profile.
bool render_rsx_stippled_horizontal_lines(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                                         std::span<std::uint8_t> depth_be) noexcept;
// Reference-only original three-segment wide LINE_STRIP path; not
// installed in the live consumer or a general line backend.
bool render_rsx_wide_line_strip(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                               std::span<std::uint8_t> depth_be) noexcept;
// Optional bounded original width-one smooth LINE_LOOP host reference.
// Zero guest alpha only; no generalized smooth coverage policy.
bool render_rsx_smooth_line_loop(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                                std::span<std::uint8_t> depth_be) noexcept;
// Optional original TRIANGLES host reference: two complete triangles
// plus incomplete two-vertex suffix; no generalized edge tie policy.
bool render_rsx_triangle_list(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                              std::span<std::uint8_t> depth_be) noexcept;
// Optional original TRIANGLE_STRIP host reference: six ordered triangles
// with observed overlaps resolved by depth LESS; no general strip policy.
bool render_rsx_triangle_strip(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                               std::span<std::uint8_t> depth_be) noexcept;
// Optional original TRIANGLE_FAN host reference: one collinear triangle,
// five nondegenerate scope-specific triangles, no general fan policy.
bool render_rsx_triangle_fan(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                             std::span<std::uint8_t> depth_be) noexcept;
// Optional original QUAD_STRIP host reference: three ordered quads
// with the measured shared diagonal, no generalized quad decomposition.
bool render_rsx_quad_strip(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                           std::span<std::uint8_t> depth_be) noexcept;
// Optional original QUADS host reference: two self-crossing quads
// with measured diagonals and order, no general quad-list policy.
bool render_rsx_quads(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                      std::span<std::uint8_t> depth_be) noexcept;
// Optional original BACK FILL convex hexagon; fixed fan pivot and
// tenth-pixel geometry, no broad polygon/facing/culling policy.
bool render_rsx_polygon_fill(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                             std::span<std::uint8_t> depth_be) noexcept;
// Optional original BACK POINT polygon reference: six width-one samples
// with observed host edge ties; no general polygon-point policy.
bool render_rsx_polygon_points(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                               std::span<std::uint8_t> depth_be) noexcept;
// Optional original BACK LINE polygon reference: six width-one
// rectangular perimeter edges; no general polygon-line policy.
bool render_rsx_polygon_line(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                             std::span<std::uint8_t> depth_be) noexcept;
// Optional original BACK FILL polygon stipple: exact diagonal table
// only; no generalized row/column bit mapping policy.
bool render_rsx_polygon_stipple(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                                std::span<std::uint8_t> depth_be) noexcept;
// EXPERIMENTAL uncalibrated ideal area-integral smooth polygon model.
// Not part of exact renderer dispatch. No PS3 equivalence implied.
bool render_rsx_polygon_smooth_experimental(const RsxPointDraw&,std::span<std::uint8_t> color_be,
                                           std::span<std::uint8_t> depth_be) noexcept;
}
