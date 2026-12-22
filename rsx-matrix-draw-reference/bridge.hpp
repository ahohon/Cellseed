#pragma once
#include "../vp-mov-reference/dp4_constants.hpp"
#include <array>
#include <optional>
#include <span>
#include <vector>
namespace matrix_draw_ref {
using Byte=std::uint8_t;
using Bytes=std::vector<Byte>;
struct Window {
    std::uint32_t local_offset;
    std::span<const Byte> bytes;
};
// Ordered source state updates recognized as published NV40 methods. Fields
// are carried forward untouched; no rasterizer or surface effects simulated.
struct DeferredState {
    std::uint32_t fifo_byte,method,value;
};
struct Attribute {
    std::uint32_t offset=0;
    unsigned stride=0,components=0,type=0;
};
struct Vertex {
    std::uint32_t index;
    vp_mov::Register position_input,color_input;
    vp_mov::Register clip_position,color_output;
};
struct Batch {std::uint32_t start,count;};
struct Draw {
    std::uint32_t begin_byte,end_byte;
    unsigned primitive;
    std::uint32_t input_mask,result_mask,transform_timeout,fp_address,fp_control;
    Attribute position,color;
    vp_mov::MatrixConstants matrix;
    Bytes vp_code, fp_code;
    std::vector<Batch> batches;
    std::vector<Vertex> vertices;
    std::vector<DeferredState> deferred_state;
};
struct Inspection {
    // Inspection only, never render permission. All draws are immutable
    // snapshots; even a known draw without deferred state is not a frame.
    std::vector<Draw> draws;
    std::vector<DeferredState> deferred_writes;
    unsigned packets=0;
    std::optional<unsigned> pending_flip; // final guest submission token, never completed here
};
// Local offsets from guest descriptors resolve only in provided immutable
// windows. Unsupported packets/methods, incomplete state or out-of-range
// reads throw, publishing no incomplete inspection. Input need not be PUT
// published; caller must preserve and report publication provenance.
Inspection inspect(std::span<const Byte> fifo,std::span<const Window> memory);
}
