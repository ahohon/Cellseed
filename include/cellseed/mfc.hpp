#pragma once

#include "cellseed/dma.hpp"
#include <optional>

namespace cellseed {
enum class MfcFault {
    wrong_channel, missing_parameter, bad_tag_id,
    unsupported_command, unsupported_update, unread_status, no_status, dma_error
};
struct MfcDiagnostic {
    MfcFault kind;
    unsigned channel;
    std::uint32_t value = 0;
    DmaStatus dma_status = DmaStatus::ok;
};
struct MfcCounters {
    std::uint64_t gets = 0;
    std::uint64_t puts = 0;
};
[[nodiscard]] std::string_view name(MfcFault reason);

// A narrowly scoped synchronous channel model bound to one SPU and guest RAM.
// Keep this object alive across instruction-budget slices; it owns the latches.
class MfcChannels {
    friend class Spu;
    Memory& ram_;
    Spu& spu_;
    std::optional<std::uint32_t> lsa_, eah_, eal_, size_, tag_, status_;
    std::uint32_t mask_ = 0;
    std::optional<MfcDiagnostic> fault_;
    MfcCounters counters_;
    bool issue(std::uint32_t word) noexcept;
    bool write(unsigned channel, std::uint32_t value) noexcept;
    bool read(unsigned channel, std::uint32_t& value) noexcept;
    bool fail(MfcFault kind, unsigned channel, std::uint32_t value = 0,
              DmaStatus status = DmaStatus::ok) noexcept;
public:
    MfcChannels(Memory& ram, Spu& spu) : ram_(ram), spu_(spu) {}
    MfcChannels(const MfcChannels&) = delete;
    MfcChannels& operator=(const MfcChannels&) = delete;
    [[nodiscard]] Result run(std::uint64_t budget);
    [[nodiscard]] const std::optional<MfcDiagnostic>& fault() const { return fault_; }
    [[nodiscard]] MfcCounters counters() const { return counters_; }
};
} // namespace cellseed

