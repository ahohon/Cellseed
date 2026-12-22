#ifndef RSXSEED_FIFO_HPP
#define RSXSEED_FIFO_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace rsxseed {

// One already-captured, immutable byte window, not emulated DMA/guest memory.
// The byte vector serializes 32-bit words in big-endian order. The I/O base
// and entry are byte addresses, and base + size is the stop address.
struct FifoConfig {
    std::uint32_t io_base = 0;
    std::uint32_t entry = 0;
    std::uint64_t word_budget = 1'000'000;
};
struct Method {
    std::uint64_t header_address;
    std::uint64_t data_address;
    std::uint16_t offset;
    std::uint8_t subchannel;
    std::uint32_t value;
};
enum class WriteResult { ok, unsupported_method, unsupported_value, work_limit };

class MethodSink {
public:
    virtual ~MethodSink() = default;
    virtual WriteResult write(const Method& w) = 0;
};
enum class Fault {
    none, bad_window, bad_header, short_packet, method_wrap, bad_target,
    nested_call, orphan_return, unterminated_call, word_budget,
    unsupported_method, unsupported_value, sink_work_limit
};

struct FifoResult {
    Fault fault = Fault::none;
    std::uint64_t address = 0;      // Address of failure, or final position.
    std::uint32_t word = 0;         // Header/parameter that failed, when available.
    std::uint64_t words_read = 0;   // Includes visited header and parameter words.
    std::uint64_t methods_written = 0;
};

constexpr std::size_t max_input_bytes = 16u * 1024u * 1024u;
FifoResult replay_be(const std::vector<std::uint8_t>& bytes, const FifoConfig& cfg, MethodSink& sink);
const char* fault_name(Fault f) noexcept;

} // namespace rsxseed

#endif
