#include "rsx_draw_seed/draw.hpp"
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <utility>

namespace rsx_draw_seed {
namespace {

using rsxseed::WriteResult;
using raster_seed::Vertex;
constexpr std::uint32_t max_extent = 2048;
constexpr std::uint32_t max_vertices = 1u << 16;
constexpr std::uint64_t max_samples = 1u << 28;
constexpr std::uint32_t max_index_end = 1u << 24;

std::uint32_t be32(std::span<const std::uint8_t> src, std::size_t i) noexcept {
    return (std::uint32_t{src[i]} << 24) | (std::uint32_t{src[i+1]} << 16) |
           (std::uint32_t{src[i+2]} << 8) | std::uint32_t{src[i+3]};
}

// Decode an IEEE binary32 word only if it represents an exact signed Q8
// coordinate. No host FP rounding mode or undocumented RSX quantization.
std::optional<std::int32_t> exact_q8(std::uint32_t word) noexcept {
    if ((word & 0x7fffffffu) == 0) return 0;
    const auto exponent = (word >> 23) & 0xffu;
    if (exponent < 119 || exponent > 131) return std::nullopt;
    const auto shift = 142u - exponent; // 11..23 after range check
    const auto mantissa = (word & 0x7fffffu) | (1u << 23);
    if ((mantissa & ((1u << shift) - 1)) != 0) return std::nullopt;
    const auto result = static_cast<std::int32_t>(mantissa >> shift);
    if (result > 4096) return std::nullopt;
    return (word >> 31) != 0 ? -result : result;
}

class Collect final : public rsxseed::MethodSink {
    std::span<const std::uint8_t> mem_;
    const Options& options_;
    std::optional<std::uint32_t> offset_;
    std::uint32_t stride_ = 0, second_stride_ = 0;
    std::optional<std::uint32_t> second_offset_;
    std::size_t begin_ = 0;
    bool active_ = false;
    raster_seed::Rect scissor_;
    void set_scissor_axis(std::uint32_t value, bool horizontal) {
        // PSL1GHT u16 origin, u16 extent. Clip *before* narrowing to
        // RasterSeed bounds: 65535 + 65535 must not wrap on the capture.
        const std::uint32_t origin = value & 0xffffu, length = value >> 16;
        const auto limit = horizontal ? options_.width : options_.height;
        const auto lo = std::min(origin, limit), hi = std::min(origin + length, limit);
        if (horizontal) {
            scissor_.x = static_cast<std::int32_t>(lo); scissor_.width = hi - lo;
        } else {
            scissor_.y = static_cast<std::int32_t>(lo); scissor_.height = hi - lo;
        }
    }
    WriteResult fail(const char* diagnostic, WriteResult r = WriteResult::unsupported_value) {
        error = diagnostic; return r;
    }

    WriteResult batch(std::uint32_t word) {
        if (!active_) return fail("vertex batch outside BEGIN/END");
        const auto start = word & 0x00ffffffu;
        const auto count = (word >> 24) + 1;
        if (count > max_index_end - start) return fail("vertex batch crosses 24-bit index range");
        if (count > options_.vertex_budget - vertices.size())
            return fail("vertex budget exhausted", WriteResult::work_limit);
        const auto last = std::uint64_t{*offset_} + std::uint64_t{start + count - 1} * stride_;
        if (last > mem_.size() || mem_.size() - last < 16)
            return fail("vertex array read outside local capture");

        if (options_.attribute1_float2) {
            const auto last1=std::uint64_t{*second_offset_}+std::uint64_t{start+count-1}*second_stride_;
            if (last1>mem_.size() || mem_.size()-last1<8) return fail("attribute 1 outside vertex snapshot");
        }
        for (auto v = start; v < start + count; ++v) {
            const auto at = static_cast<std::size_t>(std::uint64_t{*offset_} + std::uint64_t{v} * stride_);
            const auto x = exact_q8(be32(mem_, at)), y = exact_q8(be32(mem_, at + 4));
            const auto z = be32(mem_, at + 8), w = be32(mem_, at + 12);
            if (!x || !y || (z & 0x7fffffffu) != 0 || w != 0x3f800000u)
                return fail("expected exact Q8 x/y, zero z and +1 w in float4");
            if (options_.attribute1_float2) {
                const auto at1=static_cast<std::size_t>(std::uint64_t{*second_offset_}+std::uint64_t{v}*second_stride_);
                const auto a=exact_q8(be32(mem_,at1)),b=exact_q8(be32(mem_,at1+4));
                if (!a || !b) return fail("attribute 1 must be an exact Q8 float2");
                attribute1.push_back({*a,*b});
            }
            vertices.push_back(Vertex{*x, *y, options_.ink});
        }
        return WriteResult::ok;
    }

public:
    const char* error = nullptr;
    std::vector<Vertex> vertices;
    std::vector<Attribute2> attribute1;
    std::vector<Scope> scopes;
    Collect(std::span<const std::uint8_t> mem, const Options& opt) : mem_(mem), options_(opt), scissor_(opt.scissor) {}
    bool active() const noexcept { return active_; }

    WriteResult write(const rsxseed::Method& m) override {
        if (m.subchannel != 0)
            return fail("only subchannel 0 is supported", WriteResult::unsupported_method);
        switch (m.offset) {
        case 0x08c0: // NV40TCL_SCISSOR_HORIZ
        case 0x08c4: // NV40TCL_SCISSOR_VERT
            if (active_) return fail("scissor change inside BEGIN/END outside this subset");
            set_scissor_axis(m.value, m.offset == 0x08c0);
            return WriteResult::ok;
        case 0x1744: { // documented VTXFMT(1), exact float2 for our own shader
            if (!options_.attribute1_float2) return fail("attribute 1 not enabled in this fixture",WriteResult::unsupported_method);
            if (active_) return fail("attribute 1 format changed inside BEGIN/END");
            const auto stride=(m.value>>8)&0xffu;
            if ((m.value&0xffff00ffu)!=0x22u || stride<8 || stride%4)
                return fail("attribute 1 needs frequency=0, float2, aligned stride>=8");
            second_stride_=stride;return WriteResult::ok;
        }
        case 0x1684: // documented VTXBUF_ADDRESS(1)
            if (!options_.attribute1_float2) return fail("attribute 1 not enabled in this fixture",WriteResult::unsupported_method);
            if (active_ || (m.value&0xf0000003u)) return fail("bad attribute 1 snapshot binding");
            second_offset_=m.value;return WriteResult::ok;
        case 0x1740: { // attribute 0 VTXFMT
            if (active_) return fail("attribute format changed inside BEGIN/END");
            const auto stride = (m.value >> 8) & 0xffu;
            if ((m.value & 0xffff00ffu) != 0x42u || stride < 16 || (stride & 3u) != 0)
                return fail("only frequency=0, type F32, count=4 and aligned stride>=16 supported");
            stride_ = stride;
            return WriteResult::ok;
        }
        case 0x1680: // attribute 0 VTXBUF; offset bits 0..27
            if (active_) return fail("attribute address changed inside BEGIN/END");
            if ((m.value & 0xf0000003u) != 0)
                return fail("only aligned DMA0/local vertex offsets are supported");
            offset_ = m.value;
            return WriteResult::ok;
        case 0x1714: // cache invalidation emitted by PSL1GHT; immutable source
            if (active_ || m.value != 0) return fail("unsupported cache invalidate");
            return WriteResult::ok;
        case 0x1808: // BEGIN/END
            if (m.value == 5) { // TRIANGLES, independent triangle list
                if (active_ || !offset_ || !stride_) return fail("BEGIN requires bound attribute and no open primitive");
                if (options_.attribute1_float2 && (!second_offset_ || !second_stride_))
                    return fail("BEGIN missing required attribute 1 binding");
                active_ = true;
                begin_ = vertices.size();
                return WriteResult::ok;
            }
            if (m.value == 0) { // STOP
                if (!active_ || vertices.size() == begin_ || (vertices.size() - begin_) % 3 != 0)
                    return fail("END requires an open complete nonempty triangle list");
                active_ = false;
                scopes.push_back({vertices.size(),scissor_});
                return WriteResult::ok;
            }
            return fail("only BEGIN TRIANGLES and END supported");
        case 0x1814:
            return batch(m.value);
        default:
            return fail("undecoded vertex method", WriteResult::unsupported_method);
        }
    }
};

} // namespace

Result experiment(const std::vector<std::uint8_t>& fifo_be,
                  std::span<const std::uint8_t> vertex_words_be, const Options& opt) {
    Result out;
    if (opt.width == 0 || opt.height == 0 || opt.width > max_extent || opt.height > max_extent ||
        opt.vertex_budget > max_vertices || opt.sample_budget > max_samples ||
        opt.fifo.word_budget > 20'000'000 ||
        vertex_words_be.size() > rsxseed::max_input_bytes) {
        out.error = "invalid experiment extent or budget";
        return out;
    }
    Collect sink(vertex_words_be, opt);
    out.fifo = rsxseed::replay_be(fifo_be, opt.fifo, sink);
    if (out.fifo.fault != rsxseed::Fault::none) {
        out.error = sink.error ? sink.error : rsxseed::fault_name(out.fifo.fault);
        return out;
    }
    if (sink.active() || sink.scopes.empty()) {
        out.error = "capture must contain complete BEGIN/END";
        return out;
    }

    std::vector<raster_seed::Rgba8> pixels(std::size_t{opt.width} * opt.height, opt.background);
    const raster_seed::Target dst{pixels, opt.width, opt.height, opt.width};
    std::uint64_t sampled = 0, covered = 0;
    try {
        std::size_t i = 0;
        for (const auto& scope : sink.scopes) {
            for (; i < scope.end; i += 3) {
                const auto draw = raster_seed::triangle(dst, sink.vertices[i], sink.vertices[i+1], sink.vertices[i+2],
                               {opt.viewport, scope.scissor, opt.sample_budget - sampled});
                sampled += draw.candidates;
                covered += draw.covered;
            }
        }
    } catch (const std::invalid_argument& e) {
        out.error = e.what();
        return out;
    }
    out.pixels = std::move(pixels);
    out.primitives = sink.scopes.size();
    out.scopes = std::move(sink.scopes);
    out.vertices = sink.vertices.size();
    out.decoded_vertices = std::move(sink.vertices);
    out.attribute1 = std::move(sink.attribute1);
    out.samples_examined = sampled;
    out.samples_covered = covered;
    return out;
}
} // namespace rsx_draw_seed
