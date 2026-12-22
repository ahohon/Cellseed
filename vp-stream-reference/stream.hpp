#pragma once
#include "../textured-triangle-reference/triangle.hpp"
#include "../vp-mov-reference/vp.hpp"
#include <memory>
namespace vp_stream {
using Bytes=textured_ref::Bytes;
using Image=textured_ref::Image;
struct Executable {
    Bytes raw;
    vp_mov::Program vp;
    std::string source;
};
struct Draw {
    unsigned start_slot;
    std::shared_ptr<const Executable> program;
    textured_ref::Prepared input;
    Image software;
};
struct Plan {
    std::vector<Draw> draws;
    unsigned uploads=0;
};
constexpr unsigned slots=16, max_uploads=8, max_draws=8;
constexpr std::size_t fifo_cap=4096, vertex_cap=65536, texture_cap=262144;
// Validate the entire immutable stream before publishing any draws or compiling code.
Plan prepare(const Bytes& fifo,const Bytes& vertices,const Bytes& texture);
}
