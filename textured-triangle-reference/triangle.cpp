#include "triangle.hpp"
#include <algorithm>
#include <stdexcept>
namespace textured_ref {
namespace {
void big(Bytes& b,std::uint32_t word) {
    for (unsigned shift:{24u,16u,8u,0u}) b.push_back(static_cast<std::uint8_t>(word>>shift));
}
// Accept a state preamble, then a draw segment in this one-draw experiment.
// The same real FIFO traversal controls branches and order; canonical value
// packets are replayed by the existing narrow state and geometry decoders.
struct Split final : rsxseed::MethodSink {
    Bytes texture,draw;
    bool started=false;
    rsxseed::WriteResult write(const rsxseed::Method& m) override {
        using R=rsxseed::WriteResult;
        if (m.subchannel) return R::unsupported_method;
        const bool tex=(m.offset>=0x1a00 && m.offset<=0x1a18) || m.offset==0x1840;
        if (tex && started) return R::unsupported_value;
        if (!tex) started=true;
        auto& dst=tex?texture:draw;
        if(dst.size()+8>4096) return R::work_limit;
        big(dst,0x40000u|m.offset);big(dst,m.value);return R::ok;
    }
};
std::int64_t cross(std::int64_t ax,std::int64_t ay,std::int64_t bx,std::int64_t by,
                   std::int64_t x,std::int64_t y) { return (bx-ax)*(y-ay)-(by-ay)*(x-ax); }
std::int32_t q16(std::int64_t n,std::int64_t d) {
    n*=256;if(d<0){n=-n;d=-d;}return static_cast<std::int32_t>(n/d-(n%d<0 ? 1 : 0));
}
}
Prepared decode(const Bytes& fifo,const Bytes& vertices,const Bytes& mem) {
    if (fifo.size()>4096 || vertices.size()>65536)throw std::invalid_argument("fixture byte budget exceeded");
    Split split;const auto replay=rsxseed::replay_be(fifo,{0,0,1024},split);
    if(replay.fault!=rsxseed::Fault::none)throw std::invalid_argument(rsxseed::fault_name(replay.fault));
    auto tex=texture_ref::Texture::decode(split.texture,mem);
    rsx_draw_seed::Options o{};o.attribute1_float2=true;
    const auto geom=rsx_draw_seed::experiment(split.draw,vertices,o);
    if(!geom)throw std::invalid_argument(geom.error);
    if(geom.primitives!=1 || geom.scopes.size()!=1 || geom.scopes[0].end!=3 ||
       geom.decoded_vertices.size()!=3 || geom.attribute1.size()!=3)
        throw std::invalid_argument("textured fixture requires one validated three-vertex draw");
    const auto& p=geom.decoded_vertices;const auto& t=geom.attribute1;
    return {std::move(tex),{p[0],p[1],p[2]},{t[0],t[1],t[2]},geom.scopes[0].scissor};
}
Image software(const Prepared& tri) {
    Image mask{},out{};auto p=tri.positions;
    constexpr Pixel ink{255,255,255,255};
    for (auto& vertex:p)vertex.color=ink;
    (void)raster_seed::triangle({mask,4,4,4},p[0],p[1],p[2],{{0,0,4,4},tri.scissor});
    const auto& [a,b,c]=p;
    const auto area=cross(a.x,a.y,b.x,b.y,c.x,c.y);
    if (!area)return out;
    // Pixel centers in signed Q8 NDC; using w=1 makes UV affine for this fixture.
    for (int y=0;y<4;++y) for(int x=0;x<4;++x) if(mask[4*y+x]==ink) {
        const auto sx=64*(2*x+1)-256,sy=256-64*(2*y+1);
        const auto wa=cross(b.x,b.y,c.x,c.y,sx,sy),wb=cross(c.x,c.y,a.x,a.y,sx,sy),wc=area-wa-wb;
        const auto& [s,t,r]=tri.uv;
        out[4*y+x]=tri.texture.nearest(q16(wa*s.a+wb*t.a+wc*r.a,area),q16(wa*s.b+wb*t.b+wc*r.b,area));
    }
    return out;
}
}
