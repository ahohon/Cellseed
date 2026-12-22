#include "rsxseed/fifo.hpp"
#include <optional>

namespace rsxseed {
namespace {

std::uint32_t read_be(const std::vector<std::uint8_t>& b, std::size_t i) noexcept {
    return (std::uint32_t{b[i]} << 24) | (std::uint32_t{b[i + 1]} << 16) |
           (std::uint32_t{b[i + 2]} << 8) | std::uint32_t{b[i + 3]};
}

Fault map_write(WriteResult r) noexcept {
    switch (r) {
    case WriteResult::ok: return Fault::none;
    case WriteResult::unsupported_method: return Fault::unsupported_method;
    case WriteResult::unsupported_value: return Fault::unsupported_value;
    case WriteResult::work_limit: return Fault::sink_work_limit;
    }
    return Fault::unsupported_method;
}
} // namespace

FifoResult replay_be(const std::vector<std::uint8_t>& bytes, const FifoConfig& cfg, MethodSink& sink) {
    constexpr std::uint64_t addr_space = std::uint64_t{1} << 32;
    FifoResult result{};
    auto fail = [&](Fault f, std::uint64_t addr, std::uint32_t w = 0) {
        result.fault = f;
        result.address = addr;
        result.word = w;
        return result;
    };
    if (bytes.size() > max_input_bytes || (bytes.size() & 3u) || (cfg.io_base & 3u))
        return fail(Fault::bad_window, cfg.io_base);
    const std::uint64_t end = std::uint64_t{cfg.io_base} + bytes.size();
    if (end > addr_space || cfg.entry < cfg.io_base || cfg.entry > end || (cfg.entry & 3u))
        return fail(Fault::bad_window, cfg.entry);

    std::uint64_t pos = cfg.entry;
    std::optional<std::uint64_t> ret;
    auto read = [&](std::uint64_t addr) {
        ++result.words_read;
        return read_be(bytes, static_cast<std::size_t>(addr - cfg.io_base));
    };

    for (;;) {
        if (pos == end)
            return ret ? fail(Fault::unterminated_call, pos) : fail(Fault::none, pos);
        if (result.words_read == cfg.word_budget)
            return fail(Fault::word_budget, pos);
        const auto header_address = pos;
        const auto word = read(pos);
        pos += 4;

        const auto control_tag = word & 3u;
        const bool old_jump = (word & 0xe0000003u) == 0x20000000u;
        const bool new_jump = control_tag == 1;
        const bool call = control_tag == 2;
        if (old_jump || new_jump || call) {
            const auto target = word & (old_jump ? 0x1ffffffcu : 0xfffffffcu);
            if (call && ret)
                return fail(Fault::nested_call, header_address, word);
            if (target < cfg.io_base || target > end || (call && target == end))
                return fail(Fault::bad_target, header_address, word);
            if (call) ret = pos;
            pos = target;
            continue;
        }
        if (word == 0x00020000u) {
            if (!ret) return fail(Fault::orphan_return, header_address, word);
            pos = *ret;
            ret.reset();
            continue;
        }

        // NV4-style method packet subset. No extended IB or SLI fields.
        const auto mode = word & 0xe0030003u;
        if (mode != 0 && mode != 0x40000000u)
            return fail(Fault::bad_header, header_address, word);
        const bool fixed = mode != 0;
        const auto count = (word >> 18) & 0x7ffu;
        const auto offset = word & 0x1ffcu;
        const auto sub = static_cast<std::uint8_t>((word >> 13) & 7u);
        if (count > (end - pos) / 4)
            return fail(Fault::short_packet, header_address, word);
        if (!fixed && count > 0 && offset + (count - 1) * 4 > 0x1ffcu)
            return fail(Fault::method_wrap, header_address, word);
        if (count > cfg.word_budget - result.words_read)
            return fail(Fault::word_budget, header_address, word);
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto value = read(pos);
            const auto m = static_cast<std::uint16_t>(offset + (fixed ? 0u : i * 4));
            const auto fault = map_write(sink.write(Method{header_address, pos, m, sub, value}));
            if (fault != Fault::none) return fail(fault, pos, value);
            ++result.methods_written;
            pos += 4;
        }
    }
}

const char* fault_name(Fault f) noexcept {
    switch (f) {
    case Fault::none: return "none";
    case Fault::bad_window: return "invalid input window";
    case Fault::bad_header: return "unsupported FIFO header";
    case Fault::short_packet: return "truncated method packet";
    case Fault::method_wrap: return "increasing packet would wrap the method space";
    case Fault::bad_target: return "branch outside capture window";
    case Fault::nested_call: return "nested FIFO call";
    case Fault::orphan_return: return "FIFO return without a call";
    case Fault::unterminated_call: return "capture ended inside a FIFO call";
    case Fault::word_budget: return "FIFO word budget exhausted";
    case Fault::unsupported_method: return "unsupported sink method or subchannel";
    case Fault::unsupported_value: return "unsupported sink parameter";
    case Fault::sink_work_limit: return "sink work budget exhausted";
    }
    return "unknown fault";
}
} // namespace rsxseed
