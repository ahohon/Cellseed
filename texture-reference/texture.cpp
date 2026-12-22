#include "texture.hpp"
#include "rsxseed/fifo.hpp"
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
namespace texture_ref {
namespace {
using R=rsxseed::WriteResult;
struct Slot0 final : rsxseed::MethodSink {
    std::optional<std::uint32_t> offset,pitch,width,height;
    unsigned bytes_per_texel=0;
    bool dummy_rgb555=false,dummy_rgb888=false;
    bool remap=false,filter=false,wrap=false,enabled=false;
    const char* error=nullptr;
    R bad(const char* msg) { error=msg; return R::unsupported_value; }
    R write(const rsxseed::Method& m) override {
        const auto w=m.value;
        if (m.subchannel) return R::unsupported_method;
        switch (m.offset) {
        case 0x1a00:
            if (w%4) return bad("fixture offset must be four-byte aligned");
            offset=w; return R::ok;
        case 0x1a04:
            // Count=1, SDK bit 15, LIN+A8R8G8B8, 2D, no border, DMA0.
            dummy_rgb555=(w==0x0001bd29u);
            dummy_rgb888=(w==0x0001be29u);
            if (w==0x0001a529u || dummy_rgb888) bytes_per_texel=4;
            else if (w==0x0001a429u || dummy_rgb555) bytes_per_texel=2;
            else return bad("need local linear normalized 2D A8R8G8B8, R5G6B5, D1R5G5B5 or D8R8G8B8, one level");
            return R::ok;
        case 0x1a10:
            if (w!=0xaae4) return bad("need identity channel remap");
            remap=true; return R::ok;
        case 0x1a18: {
            const auto x=w>>16,y=w&0xffff;
            if (!x || !y || x>256 || y>256) return bad("texture dimensions outside fixture 1..256");
            width=x; height=y; return R::ok;
        }
        case 0x1840:
            if ((w>>16)!=0x10 || (w&0xffff)==0 || w%4)
                return bad("need depth one, reserved pitch bits clear, four-byte-aligned row pitch");
            pitch=w&0xffff; return R::ok;
        case 0x1a0c:
            if (w!=0x80000000u) return bad("need enabled level 0, no aniso/alternate LOD");
            enabled=true; return R::ok;
        case 0x1a14:
            // SDK nearest min/mag + convolution selector 1, bias zero.
            // No convolution mode is sampled in this fixture.
            if (w!=0x01012000u) return bad("need explicit nearest/nearest fixture filter");
            filter=true; return R::ok;
        case 0x1a08:
            if (w!=0x00030303u) return bad("need S/T/R clamp-to-edge, no gamma/remap extras");
            wrap=true; return R::ok;
        default: return R::unsupported_method;
        }
    }
};
unsigned index(std::int32_t uv,unsigned extent) {
    if (uv<=0) return 0;
    if (uv>=65536) return extent-1;
    return (static_cast<std::uint32_t>(uv)*extent)>>16;
}
}
Texture::Texture(unsigned w,unsigned h,std::vector<Pixel> data)
    :width_(w),height_(h),texels_(std::move(data)) {}
Texture Texture::decode(const Bytes& fifo,std::span<const std::uint8_t> memory) {
    if (fifo.size()>4096 || memory.size()>16*1024*1024)
        throw std::invalid_argument("fixture input budget exceeded");
    Slot0 s;
    const auto r=rsxseed::replay_be(fifo,{0,0,1024},s);
    if (r.fault!=rsxseed::Fault::none)
        throw std::invalid_argument(s.error?s.error:rsxseed::fault_name(r.fault));
    if (!s.offset || !s.pitch || !s.width || !s.height || !s.bytes_per_texel || !s.remap ||
        !s.filter || !s.wrap || !s.enabled) throw std::invalid_argument("missing slot-zero texture state");
    const auto width=*s.width,height=*s.height,stride=*s.pitch,offset=*s.offset;
    const auto bpp=s.bytes_per_texel;
    const auto end=std::uint64_t{offset}+std::uint64_t{height-1}*stride+width*bpp;
    if (stride<width*bpp || end>memory.size()) throw std::invalid_argument("short pitch or texture outside fixture memory");
    std::vector<Pixel> pixels; pixels.reserve(width*height);
    for (unsigned y=0;y<height;++y) for (unsigned x=0;x<width;++x) {
        const auto i=std::size_t{offset}+std::size_t{y}*stride+x*bpp;
        if (bpp==4) {
            pixels.push_back({memory[i+1],memory[i+2],memory[i+3],s.dummy_rgb888?std::uint8_t(255):memory[i]});
        } else {
            // The public texture-format fixture corroborates bit replication,
            // not ideal UNORM scaling; see the separately pinned RGB565 test.
            const unsigned v=unsigned(memory[i])<<8 | memory[i+1];
            const unsigned b=v&31;
            if (s.dummy_rgb555) {
                // Top bit is dummy, not alpha; direct R/G/B fields.
                const unsigned r=(v>>10)&31,g=(v>>5)&31;
                pixels.push_back({std::uint8_t((r<<3)|(r>>2)),
                                  std::uint8_t((g<<3)|(g>>2)),
                                  std::uint8_t((b<<3)|(b>>2)),255});
            } else {
                const unsigned r=v>>11,g=(v>>5)&63;
                pixels.push_back({std::uint8_t((r<<3)|(r>>2)),
                                  std::uint8_t((g<<2)|(g>>4)),
                                  std::uint8_t((b<<3)|(b>>2)),255});
            }
        }
    }
    return {width,height,std::move(pixels)};
}
Pixel Texture::nearest(std::int32_t u,std::int32_t v) const {
    return texels_[index(v,height_)*width_+index(u,width_)];
}
}
