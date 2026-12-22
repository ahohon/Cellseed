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
// Explicit host-owned harness profile. Queue depth is a host-selected model
// limit (1..4), not a claim about a physical console's implementation.
struct InboundMailboxProfile { unsigned capacity; };
struct OutboundMailboxProfile { unsigned capacity; };
enum class InboundWriteStatus { accepted, disabled, full };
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
    static constexpr unsigned max_inbound_capacity_=4;
    std::array<std::uint32_t,max_inbound_capacity_> inbound_{};
    unsigned inbound_capacity_=0, inbound_head_=0, inbound_count_=0;
    [[nodiscard]] std::optional<std::uint32_t> pop_inbound() noexcept;
    static constexpr unsigned max_outbound_capacity_=4;
    std::array<std::uint32_t,max_outbound_capacity_> outbound_{};
    unsigned outbound_capacity_=0,outbound_head_=0,outbound_count_=0;
    [[nodiscard]] bool push_outbound(std::uint32_t value) noexcept;
    // This bounded MFC profile performs every accepted DMA/command
    // synchronously; only admitted outbound words await host acknowledgment.
    // No claim about asynchronous MFC or external-memory ordering.
    [[nodiscard]] bool synchronous_dsync_ready() const noexcept {
        return outbound_capacity_ && !outbound_count_;
    }
    bool issue(std::uint32_t word) noexcept;
    bool write(unsigned channel, std::uint32_t value) noexcept;
    bool read(unsigned channel, std::uint32_t& value) noexcept;
    bool fail(MfcFault kind, unsigned channel, std::uint32_t value = 0,
              DmaStatus status = DmaStatus::ok) noexcept;
public:
    MfcChannels(Memory& ram, Spu& spu) : ram_(ram), spu_(spu) {}
    MfcChannels(Memory& ram, Spu& spu, InboundMailboxProfile profile);
    MfcChannels(Memory& ram, Spu& spu, OutboundMailboxProfile profile);
    MfcChannels(Memory& ram, Spu& spu, InboundMailboxProfile inbound, OutboundMailboxProfile outbound);
    // Single-threaded host lifecycle calls between run() slices. Explicit
    // writes only; no automatic producer or guest-visible fake response.
    [[nodiscard]] InboundWriteStatus host_write_inbound(std::uint32_t value) noexcept;
    [[nodiscard]] std::optional<unsigned> inbound_count() const noexcept {
        if(!inbound_capacity_)return std::nullopt;
        return inbound_count_;
    }
    [[nodiscard]] std::optional<unsigned> inbound_capacity() const noexcept {
        if(!inbound_capacity_)return std::nullopt;
        return inbound_capacity_;
    }
    // A real host drain acknowledges a queued outbound word and frees its
    // slot. Nullopt means disabled or empty; capacity distinguishes them.
    [[nodiscard]] std::optional<std::uint32_t> host_read_outbound() noexcept;
    [[nodiscard]] std::optional<unsigned> outbound_count() const noexcept {
        if(!outbound_capacity_)return std::nullopt;
        return outbound_count_;
    }
    [[nodiscard]] std::optional<unsigned> outbound_capacity() const noexcept {
        if(!outbound_capacity_)return std::nullopt;
        return outbound_capacity_;
    }
    MfcChannels(const MfcChannels&) = delete;
    MfcChannels& operator=(const MfcChannels&) = delete;
    [[nodiscard]] Result run(std::uint64_t budget);
    [[nodiscard]] const std::optional<MfcDiagnostic>& fault() const { return fault_; }
    [[nodiscard]] MfcCounters counters() const { return counters_; }
};
} // namespace cellseed

