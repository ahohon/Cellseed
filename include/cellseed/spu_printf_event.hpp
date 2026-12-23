#pragma once
#include "cellseed/mfc.hpp"
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace cellseed {
// Explicit caller-owned queue binding. No global process/guest service,
// no implicit producer, no arbitrary PPU/host file access.
struct OwnedSpuPrintfAttachment {
    std::uint32_t thread_id=0,queue_id=0;
    unsigned port=0;
};
struct OwnedSpuPrintfEvent {
    std::uint64_t source=0,data_1=0,data_2=0,data_3=0;
    std::uint32_t queue_id=0;
    bool operator==(const OwnedSpuPrintfEvent&) const = default;
};
// Caller-selected finite byte sink; guest cannot change this policy.
enum class SpuPrintfSinkProfile { standard_8k, extended_64k, extended_256k, drainable_256k_1m, drainable_256k_2m, drainable_256k_4m };
enum class SpuPrintfEventStatus {
    captured, accepted, dispatched, bad_attachment, busy, no_event, wrong_phase,
    mailbox_state, bad_port, bad_ls_span, unsupported_format,
    no_capacity, no_cumulative_capacity, record_changed
};
[[nodiscard]] std::string_view name(SpuPrintfEventStatus status) noexcept;
enum class SpuPrintfDrainStatus { drained, bad_attachment, not_enabled, busy, mailbox_state, empty, no_capacity };
struct SpuPrintfDrainResult {
    SpuPrintfDrainStatus status=SpuPrintfDrainStatus::bad_attachment;
    unsigned count=0;
};

// A deliberately bounded, opt-in host caller service for one owned thread,
// one queue slot and the public SPU printf port 1 convention. Three explicit
// host actions: capture/drain validated ordinary word before DSYNC,
// accept/enqueue secure-send event (status0), then dispatch at the
// second RDCH wait (actual produced byte count). No automatic guest
// execution or host format-string evaluation.
class SpuPrintfEventHost {
    static constexpr unsigned argument_bytes_=256,format_limit_=256,stage_limit_=1024,default_sink_limit_=8192,medium_sink_limit_=65536,max_sink_limit_=262144,max_cumulative_limit_=1048576,larger_cumulative_limit_=2097152,largest_cumulative_limit_=4194304;
    Spu& spu_;
    MfcChannels& channels_;
    OwnedSpuPrintfAttachment attachment_;
    unsigned sink_capacity_=default_sink_limit_;
    bool drain_enabled_=false;
    unsigned cumulative_capacity_=default_sink_limit_,produced_size_=0;
    std::optional<OwnedSpuPrintfEvent> pending_;
    bool captured_=false;
    std::uint32_t argument_=0,format_=0,wait_pc_=0;
    unsigned format_size_=0,stage_size_=0,output_size_=0;
    std::array<std::uint8_t,argument_bytes_> argument_snapshot_{};
    std::array<std::uint8_t,format_limit_> format_snapshot_{};
    std::array<std::uint8_t,stage_limit_> stage_{};
    // One fixed allocation chosen at construction, no resize or growth.
    std::unique_ptr<std::uint8_t[]> output_;
    [[nodiscard]] bool attachment_fields_valid() const noexcept;
    [[nodiscard]] bool attachment_valid() const noexcept;
    [[nodiscard]] bool record_unchanged() const noexcept;
public:
    SpuPrintfEventHost(Spu& spu,MfcChannels& channels,OwnedSpuPrintfAttachment attachment,
                       SpuPrintfSinkProfile sink=SpuPrintfSinkProfile::standard_8k) noexcept;
    ~SpuPrintfEventHost();
    SpuPrintfEventHost(const SpuPrintfEventHost&)=delete;
    SpuPrintfEventHost& operator=(const SpuPrintfEventHost&)=delete;
    [[nodiscard]] bool attached() const noexcept {return attachment_valid();}
    [[nodiscard]] unsigned sink_capacity() const noexcept {return sink_capacity_;}
    [[nodiscard]] unsigned cumulative_capacity() const noexcept {return cumulative_capacity_;}
    [[nodiscard]] unsigned produced_bytes() const noexcept {return produced_size_;}
    // Trusted caller-owned output buffer. Whole committed sink only,
    // explicitly requested, no automatic drain or mailbox response.
    [[nodiscard]] SpuPrintfDrainResult drain_committed(std::span<std::uint8_t> destination) noexcept;
    [[nodiscard]] SpuPrintfEventStatus capture_arguments() noexcept;
    [[nodiscard]] SpuPrintfEventStatus accept_event() noexcept;
    [[nodiscard]] SpuPrintfEventStatus dispatch_event() noexcept;
    [[nodiscard]] const std::optional<OwnedSpuPrintfEvent>& pending_event() const noexcept {return pending_;}
    [[nodiscard]] std::span<const std::uint8_t> output() const noexcept {
        return {output_.get(),output_size_};
    }
};
} // namespace cellseed
