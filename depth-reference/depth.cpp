#include "depth.hpp"
#include <algorithm>
#include <stdexcept>

namespace depth_ref {
namespace {
constexpr unsigned far_value = 65535;
bool compare(Compare f, unsigned incoming, unsigned stored) {
    switch (f) {
    case Compare::never: return false;
    case Compare::less: return incoming<stored;
    case Compare::equal: return incoming==stored;
    case Compare::lequal: return incoming<=stored;
    case Compare::greater: return incoming>stored;
    case Compare::notequal: return incoming!=stored;
    case Compare::gequal: return incoming>=stored;
    case Compare::always: return true;
    }
    throw std::invalid_argument("invalid comparison");
}
struct State final : rsxseed::MethodSink {
    std::optional<bool> test, mask;
    std::optional<Compare> func;
    std::optional<std::uint32_t> clear_word;
    Samples depth{};
    Color color{};
    unsigned clears=0;
    rsxseed::WriteResult write(const rsxseed::Method& m) override {
        using R=rsxseed::WriteResult;
        if (m.subchannel) return R::unsupported_method;
        switch (m.offset) {
        case 0x0a6c: // NV40TCL_DEPTH_FUNC
            if (m.value<0x200 || m.value>0x207) return R::unsupported_value;
            func=static_cast<Compare>(m.value-0x200); return R::ok;
        case 0x0a70: case 0x0a74: // WRITE_ENABLE, TEST_ENABLE
            if (m.value>1) return R::unsupported_value;
            (m.offset==0x0a70 ? mask : test) = m.value!=0; return R::ok;
        case 0x1d8c: // CLEAR_VALUE_DEPTH: latch data, don't clear or infer packing
            clear_word=m.value; return R::ok;
        case 0x1d94: // CLEAR_BUFFERS. Only exact depth-only request and one fixture convention.
            if (m.value!=1 || !clear_word || *clear_word!=0xffffff00u)
                return R::unsupported_value;
            depth.fill(far_value); ++clears; return R::ok;
        case 0x0100: // zero NOP emitted directly after ClearSurface by PSL1GHT
            return m.value==0 ? R::ok : R::unsupported_value;
        default: return R::unsupported_method;
        }
    }
};
}

Result run(const std::vector<Step>& steps) {
    auto fail=[](std::string message) { Result out{}; out.error=std::move(message); return out; };
    if (steps.empty() || steps.size()>4096) return fail("expected 1..4096 state/draw steps");
    State state; Result result{};
    for (const auto& step : steps) {
        if (step.methods_be.size()>4096) return fail("state snapshot exceeds 4096 bytes");
        const auto replay=rsxseed::replay_be(step.methods_be,{0,0,1024},state);
        if (replay.fault!=rsxseed::Fault::none) return fail(rsxseed::fault_name(replay.fault));
        if (!step.draw) continue;
        if (!state.clears || !state.test || !state.mask || !state.func)
            return fail("draw requires explicit clear and all three depth controls");
        const auto& d=*step.draw;
        if (d.vertices[1].color!=d.vertices[0].color || d.vertices[2].color!=d.vertices[0].color)
            return fail("reference supports flat uniform paint only");
        auto vertices=d.vertices;
        constexpr Pixel on{255,255,255,255};
        for (auto& v:vertices) v.color=on;
        Color mask{};
        try { (void)raster_seed::triangle({mask,4,4,4},vertices[0],vertices[1],vertices[2],{{0,0,4,4},d.scissor}); }
        catch (const std::invalid_argument& e) { return fail(e.what()); }
        for (unsigned i=0;i<16;++i) {
            if (mask[i]!=on) continue;
            ++result.candidates;
            if (*state.test && !compare(*state.func,d.reference_z,state.depth[i])) continue;
            ++result.passed;
            state.color[i]=d.vertices[0].color;
            if (*state.test && *state.mask) state.depth[i]=d.reference_z;
        }
        result.draws.push_back({{*state.test,*state.mask,*state.func},d});
    }
    if (!state.clears) return fail("missing supported depth clear");
    result.color=state.color; result.depth=state.depth; result.clears=state.clears;
    return result;
}
}
