#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace cellseed {
struct RsxRasterState;
struct RsxTransformState;
struct RsxShaderParameters;
struct RsxVertexArrays;
struct RsxFragmentBinding;
struct RsxSurfaceState;
struct RsxClearState;
struct RsxPrimitiveState;

// Private draw-state snapshots and independent copies of guest source bytes.
// Attribute span begins at offset + first*stride and ends after the final
// element (stride gaps included). Unused slots have empty spans.
// Fragment code is the first 16 bytes at the validated local binding.
// No live guest-memory pointer or mutable state is exposed.
struct RsxPointDraw {
    const RsxRasterState& raster;
    const RsxTransformState& transform;
    const RsxShaderParameters& parameters;
    const RsxVertexArrays& arrays;
    const RsxFragmentBinding& fragment;
    const RsxSurfaceState& surface;
    const RsxClearState& clear;
    const RsxPrimitiveState& primitive;
    std::uint32_t first,count;
    std::array<std::span<const std::uint8_t>,16> attributes{};
    std::span<const std::uint8_t> fragment_code;
    // Host-admitted second original buffer; default remains first/owned.
    bool second_original_buffer=false;
    // Owned unit-zero linear A8R8G8B8 snapshot, 2x2 with 12-byte pitch.
    std::span<const std::uint8_t> owned_texture{};
};

// Called only after the whole bounded batch has validated. The target spans
// are independent, private pitched BE bytes, already containing staged
// clear effects and any preceding accepted draw in the same transaction.
// Return false on unsupported input; the caller discards
// both buffers and all staged state. True is only allowed after actual
// renderer execution; caller validates padding after each call and commits
// valid ranges only after EVERY planned draw accepts.
// Renderer must not retain spans, throw, access live guest memory, or have
// external side effects. No renderer is installed by the default CLI.
using RsxPointRenderer=bool(*)(const RsxPointDraw&,std::span<std::uint8_t>,
                             std::span<std::uint8_t>) noexcept;
}
