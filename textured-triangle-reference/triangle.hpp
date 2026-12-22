#pragma once
#include "rsx_draw_seed/draw.hpp"
#include "../texture-reference/texture.hpp"
#include <array>
namespace textured_ref {
using Bytes=texture_ref::Bytes;
using Pixel=texture_ref::Pixel;
using Image=std::array<Pixel,16>;
struct Prepared {
    texture_ref::Texture texture;
    std::array<raster_seed::Vertex,3> positions;
    std::array<rsx_draw_seed::Attribute2,3> uv;
    raster_seed::Rect scissor;
};
Prepared decode(const Bytes& commands,const Bytes& vertices,const Bytes& texture_memory);
Image software(const Prepared& triangle);
}
