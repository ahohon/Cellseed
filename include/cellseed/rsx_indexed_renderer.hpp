#pragma once
#include <array>
#include <cstdint>
#include <span>
namespace cellseed {
struct RsxRasterState;struct RsxShaderParameters;struct RsxVertexArrays;struct RsxFragmentBinding;struct RsxSurfaceState;struct RsxClearState;struct RsxIndexedMetadata;struct RsxFontMetadata;struct RsxTextureDescriptorMetadata;
// Optional explicit mathematical renderer; borrowed views reference private
// snapshots only. No Memory, guest addresses, OS access or retained spans.
struct RsxIndexedDraw {
    const RsxRasterState& raster;const RsxShaderParameters& parameters;const RsxVertexArrays& arrays;
    const RsxFragmentBinding& fragment;const RsxSurfaceState& surface;const RsxClearState& clear;
    const RsxIndexedMetadata& indexed;const RsxTextureDescriptorMetadata& texture;
    std::uint32_t vertex_count;
    std::array<std::span<const std::uint8_t>,16> attributes{};
    std::span<const std::uint8_t> indices,vertex_program,fragment_program,texture_bytes;
};
struct RsxIndexedRenderOutcome {std::uint64_t triangles=0,depth_passes=0,fp_calls=0;bool uncalibrated=false;};
using RsxIndexedRenderer=bool(*)(const RsxIndexedDraw&,std::span<std::uint8_t>,std::span<std::uint8_t>,RsxIndexedRenderOutcome&) noexcept;
struct RsxIndexedBridgeStats {std::uint64_t committed_draws=0,triangles=0,depth_passes=0,fp_calls=0;bool uncalibrated=false;};
// Distinct explicit ideal font callback, with private immutable sources
// and private A/Z attachments. No raw guest memory or retained views.
struct RsxFontDraw {
    const RsxFontMetadata& font;const RsxRasterState& raster;const RsxVertexArrays& arrays;
    const RsxSurfaceState& surface;const RsxClearState& clear;const RsxTextureDescriptorMetadata& texture;
    std::span<const std::uint8_t> vertex_program,fragment_program,position,color,uv,atlas;
};
struct RsxFontRenderOutcome {std::uint64_t quads=0,covered=0,transparent=0,foreground=0,changed=0;bool uncalibrated=false;};
using RsxFontRenderer=bool(*)(const RsxFontDraw&,std::span<std::uint8_t>,std::span<std::uint8_t>,RsxFontRenderOutcome&) noexcept;
struct RsxFontBridgeStats {std::uint64_t committed_draws=0,quads=0,covered=0,transparent=0,foreground=0,changed=0;bool uncalibrated=false;};
}
