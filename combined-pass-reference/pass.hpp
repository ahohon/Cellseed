#pragma once
#include "../textured-triangle-reference/triangle.hpp"
#include "../depth-reference/depth.hpp"
namespace combined_ref {
using namespace textured_ref;
struct Pass {
    std::array<Prepared,2> triangles;
    std::array<depth_ref::Settings,2> state;
    std::array<std::uint16_t,2> fixture_z;
    Image software_rgba;
    depth_ref::Samples software_depth;
};
// Z values are external synthetic constants; all vertices, UV, scissor, depth
// control and texture configuration come from the supplied guest snapshots.
Pass decode(const Bytes& fifo,const Bytes& vertices,const Bytes& texture_memory,
            std::array<std::uint16_t,2> fixture_z);
}
