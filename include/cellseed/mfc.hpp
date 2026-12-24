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
// Explicit privileged caller-only interrupt-mailbox profile. Other
// class-2 sources, SPU event channels, routing and PPE delivery unmodeled.
struct InterruptMailboxProfile { unsigned capacity; };
// Two incoming single-value signal notification registers (CBEA 9.6).
// Signal-only profile refuses generic MFC/mailbox/event channels.
struct SignalNotificationProfile { unsigned config; };
// Signal plus secure-user-event handshake mailbox storage only; generic
// MFC commands and unrelated event/IRQ routes remain disabled.
struct SignalUserEventMailboxProfile { unsigned config; };
// Explicit standalone timebase injection; one tick is one decrementer
// interval, not host elapsed time, not calibrated PS3 instruction timing.
// Initial count/running state chosen by the test owner, not hardware reset.
struct DecrementerReferenceProfile {
    std::uint64_t initial_tick=0;
    std::uint32_t initial_value=0;
    bool running=false;
};
struct DecrementerReferenceState {
    std::uint64_t tick=0;
    std::uint32_t value=0;
    bool running=false,mask=false,pending=false,event_count=false;
    bool operator==(const DecrementerReferenceState&) const = default;
};
// Explicit first-owned-mmapper parameter latches only. No command issue,
// tag completion, transfer, or generic address admission at this stage.
struct OwnedMappedDmaSetupProfile {};
// Separate synchronous first-owned mapping, one 32-byte GET on tag 1.
// Tag-status channels and all PUTs remain explicitly unsupported.
struct OwnedMappedDmaGetProfile {};
// One verified GET tag1, mask2 and ALL update followed by one status read.
struct OwnedMappedDmaTagProfile {};
// Separate two-epoch synchronous tag1 GET32 then GET16 reference.
struct OwnedMappedDmaSecondGetProfile {};
// One exact return PUT16 after the two GET epochs. All destinations are
// guest-owned mapping spans; the LV2 owner must explicitly authorize the
// exact latched transaction against its registered control spans.
struct OwnedMappedDmaReturnPutProfile {};
// Separate exact four-byte response field after real PUT16; no sync or fence.
struct OwnedMappedDmaResponsePutProfile {};
// Separate fenced sync word following two already committed same-tag PUTs.
struct OwnedMappedDmaSyncPutfProfile {};
struct MfcMappedTransferSpan {std::uint64_t ea;std::uint32_t lsa,bytes;bool operator==(const MfcMappedTransferSpan&) const=default;};
struct MfcProtectedGuestSpan {std::uint64_t address,bytes;};
struct MfcOwnedMappedTagState {
    std::uint32_t mask=0;
    std::optional<std::uint32_t> status;
    unsigned reads=0;
    bool operator==(const MfcOwnedMappedTagState&) const = default;
};
struct MfcDmaSetupState {
    std::optional<std::uint32_t> lsa,eah,eal,size,tag;
    bool operator==(const MfcDmaSetupState&) const = default;
};
struct Class2MailboxState {
    bool mask=false,status=false,request_issued=false;
    std::uint64_t request_count=0; // host-visible eligible request epochs, not delivered IRQs
    bool operator==(const Class2MailboxState&) const = default;
};
enum class InboundWriteStatus { accepted, disabled, full };
struct MfcCounters {
    std::uint64_t gets = 0;
    std::uint64_t puts = 0;
};
[[nodiscard]] std::string_view name(MfcFault reason);

class SpuPrintfEventHost;

// A narrowly scoped synchronous channel model bound to one SPU and guest RAM.
// Keep this object alive across instruction-budget slices; it owns the latches.
class MfcChannels {
    friend class Spu;
    friend class SpuPrintfEventHost;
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
    static constexpr unsigned max_interrupt_capacity_=4;
    std::array<std::uint32_t,max_interrupt_capacity_> interrupt_outbound_{};
    unsigned interrupt_capacity_=0,interrupt_head_=0,interrupt_count_=0;
    Class2MailboxState class2_m_{};
    bool signal_only_=false;
    bool owned_mapped_dma_setup_=false;
    bool owned_mapped_dma_get_=false;
    bool owned_mapped_dma_tag_=false;
    bool owned_mapped_dma_second_get_=false;
    bool owned_mapped_dma_return_put_=false;
    bool owned_mapped_dma_response_put_=false;
    bool owned_mapped_dma_sync_putf_=false;
    std::array<std::optional<MfcMappedTransferSpan>,2> owned_mapped_read_spans_{};
    std::optional<MfcMappedTransferSpan> owned_mapped_put_authorization_;
    [[nodiscard]] std::optional<MfcMappedTransferSpan> owned_mapped_put_candidate() const noexcept;
    [[nodiscard]] std::optional<MfcMappedTransferSpan> owned_mapped_response_candidate() const noexcept;
    [[nodiscard]] std::optional<MfcMappedTransferSpan> owned_mapped_sync_candidate() const noexcept;
    unsigned owned_mapped_tag_reads_=0;
    std::uint32_t owned_mapped_get_completed_=0;
    unsigned signal_config_=0;
    std::array<std::optional<std::uint32_t>,2> signals_{};
    [[nodiscard]] std::optional<std::uint32_t> pop_signal(unsigned index) noexcept;
    std::optional<DecrementerReferenceState> decrementer_;
    std::shared_ptr<const TimebaseReference> shared_decrementer_timebase_;
    [[nodiscard]] bool advance_decrementer_timebase(std::uint64_t tick) noexcept;
    void initialize_synchronized_decrementer(std::shared_ptr<const TimebaseReference> owner);
    static constexpr std::uint32_t decrementer_event_=0x20u;
    void raise_decrementer_event() noexcept;
    [[nodiscard]] std::optional<unsigned> decrementer_channel_count(unsigned ch) const noexcept;
    [[nodiscard]] std::optional<std::uint32_t> pop_decrementer_event() noexcept;
    const SpuPrintfEventHost* printf_event_owner_=nullptr; // explicit caller attachment
    void refresh_class2_m() noexcept;
    [[nodiscard]] bool push_interrupt_outbound(std::uint32_t value) noexcept;
    // This bounded MFC profile performs every accepted DMA/command
    // synchronously; only admitted ordinary/interrupt outbound words await host acknowledgment.
    // No claim about asynchronous MFC or external-memory ordering.
    [[nodiscard]] bool synchronous_dsync_ready() const noexcept {
        return outbound_capacity_ && !outbound_count_ && !interrupt_count_;
    }
    bool issue(std::uint32_t word) noexcept;
    bool write(unsigned channel, std::uint32_t value) noexcept;
    bool read(unsigned channel, std::uint32_t& value) noexcept;
    bool fail(MfcFault kind, unsigned channel, std::uint32_t value = 0,
              DmaStatus status = DmaStatus::ok) noexcept;
public:
    MfcChannels(Memory& ram, Spu& spu) : ram_(ram), spu_(spu) {}
    MfcChannels(Memory& ram, Spu& spu, SignalNotificationProfile profile);
    MfcChannels(Memory& ram, Spu& spu, DecrementerReferenceProfile profile);
    // Serialized host updates only, between interpreter slices. Reject
    // retrograde tick without changing any channel state; equal tick is valid.
    [[nodiscard]] bool host_advance_decrementer_timebase(std::uint64_t tick) noexcept;
    [[nodiscard]] std::optional<DecrementerReferenceState> decrementer_state() const noexcept {return decrementer_;}

    MfcChannels(Memory& ram, Spu& spu, SignalUserEventMailboxProfile profile);
    MfcChannels(Memory&,Spu&,SignalNotificationProfile,OwnedMappedDmaSetupProfile);
    MfcChannels(Memory&,Spu&,SignalUserEventMailboxProfile,OwnedMappedDmaSetupProfile);
    MfcChannels(Memory&,Spu&,SignalNotificationProfile,OwnedMappedDmaGetProfile);
    MfcChannels(Memory&,Spu&,SignalUserEventMailboxProfile,OwnedMappedDmaGetProfile);
    MfcChannels(Memory&,Spu&,SignalNotificationProfile,OwnedMappedDmaTagProfile);
    MfcChannels(Memory&,Spu&,SignalUserEventMailboxProfile,OwnedMappedDmaTagProfile);
    MfcChannels(Memory&,Spu&,SignalNotificationProfile,OwnedMappedDmaSecondGetProfile);
    MfcChannels(Memory&,Spu&,SignalUserEventMailboxProfile,OwnedMappedDmaSecondGetProfile);
    MfcChannels(Memory&,Spu&,SignalNotificationProfile,OwnedMappedDmaReturnPutProfile);
    MfcChannels(Memory&,Spu&,SignalUserEventMailboxProfile,OwnedMappedDmaReturnPutProfile);
    MfcChannels(Memory&,Spu&,SignalNotificationProfile,OwnedMappedDmaResponsePutProfile);
    MfcChannels(Memory&,Spu&,SignalUserEventMailboxProfile,OwnedMappedDmaResponsePutProfile);
    MfcChannels(Memory&,Spu&,SignalNotificationProfile,OwnedMappedDmaSyncPutfProfile);
    MfcChannels(Memory&,Spu&,SignalUserEventMailboxProfile,OwnedMappedDmaSyncPutfProfile);
    [[nodiscard]] bool authorize_owned_mapped_sync_putf(std::uint64_t owned_arg0,std::span<const MfcProtectedGuestSpan> protected_spans) noexcept;
    // This is a historical quiescence predicate, not a drain or a rewrite.
    // Valid only for the exact bounded synchronous two-GET/three-PUT profile.
    [[nodiscard]] bool owned_mapped_sync_retired_quiescent(const Memory& owner,const Spu& member,std::uint64_t arg0) const noexcept {
        return &ram_==&owner && &spu_==&member && signal_only_ && owned_mapped_dma_sync_putf_ &&
            counters_.gets==2 && counters_.puts==3 && owned_mapped_get_completed_==2u &&
            owned_mapped_tag_reads_==3 && mask_==2 && !status_ && !lsa_ && !eah_ && !eal_ && !size_ && !tag_ &&
            !owned_mapped_put_authorization_ && !fault_ && !signals_[0] && !signals_[1] &&
            !inbound_count_ && !outbound_count_ && !interrupt_count_ && !decrementer_ &&
            !class2_m_.status && !class2_m_.request_issued && !printf_event_owner_ &&
            owned_mapped_read_spans_[0] && owned_mapped_read_spans_[1] &&
            owned_mapped_read_spans_[0]->ea==arg0 && owned_mapped_read_spans_[0]->bytes==32 &&
            owned_mapped_read_spans_[1]->bytes==16;
    }
    [[nodiscard]] const auto& owned_mapped_read_spans() const noexcept {return owned_mapped_read_spans_;}
    [[nodiscard]] bool authorize_owned_mapped_return_put(std::span<const MfcProtectedGuestSpan> protected_spans) noexcept;
    [[nodiscard]] bool authorize_owned_mapped_response_put(std::uint64_t owned_arg0,std::span<const MfcProtectedGuestSpan> protected_spans) noexcept;
    [[nodiscard]] std::optional<MfcOwnedMappedTagState> owned_mapped_tag_state() const noexcept {
        if(!owned_mapped_dma_tag_)return std::nullopt;
        return MfcOwnedMappedTagState{mask_,status_,owned_mapped_tag_reads_};
    }
    [[nodiscard]] std::optional<std::uint32_t> owned_mapped_get_completed_tags() const noexcept {
        if(!owned_mapped_dma_get_)return std::nullopt;
        return owned_mapped_get_completed_;
    }
    [[nodiscard]] std::optional<MfcDmaSetupState> owned_mapped_dma_setup_state() const noexcept {
        if(!owned_mapped_dma_setup_)return std::nullopt;
        return MfcDmaSetupState{lsa_,eah_,eal_,size_,tag_};
    }
    // Explicit shared-owner composition; no direct independent tick writes.
    MfcChannels(Memory&,Spu&,SignalNotificationProfile,std::shared_ptr<const TimebaseReference>);
    MfcChannels(Memory&,Spu&,SignalUserEventMailboxProfile,std::shared_ptr<const TimebaseReference>);
    [[nodiscard]] const auto& shared_decrementer_timebase() const noexcept {return shared_decrementer_timebase_;}
    [[nodiscard]] bool synchronize_shared_decrementer_timebase() noexcept;
    // Explicit producer only. Index zero/one selects channel 3/4.
    [[nodiscard]] bool host_write_signal(unsigned index,std::uint32_t value) noexcept;
    [[nodiscard]] std::optional<unsigned> signal_count(unsigned index) const noexcept {
        if(!signal_only_||index>=signals_.size())return std::nullopt;
        return signals_[index].has_value()?1u:0u;
    }
    [[nodiscard]] std::optional<std::uint32_t> host_peek_signal(unsigned index) const noexcept {
        if(!signal_only_||index>=signals_.size())return std::nullopt;
        return signals_[index];
    }
    MfcChannels(Memory& ram, Spu& spu, InboundMailboxProfile profile);
    MfcChannels(Memory& ram, Spu& spu, OutboundMailboxProfile profile);
    MfcChannels(Memory& ram, Spu& spu, InboundMailboxProfile inbound, OutboundMailboxProfile outbound);
    MfcChannels(Memory& ram, Spu& spu, InterruptMailboxProfile profile);
    MfcChannels(Memory& ram, Spu& spu, InboundMailboxProfile inbound, OutboundMailboxProfile outbound,
                InterruptMailboxProfile interrupt);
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
    [[nodiscard]] std::optional<std::uint32_t> host_peek_outbound() const noexcept {
        if(!outbound_count_)return std::nullopt;
        return outbound_[outbound_head_];
    }
    [[nodiscard]] bool owns_spu(const Spu& spu) const noexcept { return &spu_==&spu; }
    [[nodiscard]] std::optional<unsigned> outbound_count() const noexcept {
        if(!outbound_capacity_)return std::nullopt;
        return outbound_count_;
    }
    [[nodiscard]] std::optional<unsigned> outbound_capacity() const noexcept {
        if(!outbound_capacity_)return std::nullopt;
        return outbound_capacity_;
    }
    // Explicit privileged host operations, serialized between run slices.
    // Read/drain acknowledges data but does not clear the Class-2 M status.
    [[nodiscard]] std::optional<std::uint32_t> host_read_interrupt_outbound() noexcept;
    [[nodiscard]] std::optional<std::uint32_t> host_peek_interrupt_outbound() const noexcept {
        if(!interrupt_count_)return std::nullopt;
        return interrupt_outbound_[interrupt_head_];
    }
    [[nodiscard]] std::optional<unsigned> interrupt_outbound_count() const noexcept {
        if(!interrupt_capacity_)return std::nullopt;
        return interrupt_count_;
    }
    [[nodiscard]] std::optional<unsigned> interrupt_outbound_capacity() const noexcept {
        if(!interrupt_capacity_)return std::nullopt;
        return interrupt_capacity_;
    }
    [[nodiscard]] std::optional<Class2MailboxState> host_class2_mailbox_state() const noexcept {
        if(!interrupt_capacity_)return std::nullopt;
        return class2_m_;
    }
    [[nodiscard]] bool host_set_class2_mailbox_mask(bool enabled) noexcept;
    // A status store opens a new request epoch. W1C clears M only
    // if level source is no longer set; a zero write does not clear M.
    [[nodiscard]] bool host_write_class2_mailbox_status(bool clear_m) noexcept;
    MfcChannels(const MfcChannels&) = delete;
    MfcChannels& operator=(const MfcChannels&) = delete;
    [[nodiscard]] Result run(std::uint64_t budget);
    [[nodiscard]] const std::optional<MfcDiagnostic>& fault() const { return fault_; }
    [[nodiscard]] MfcCounters counters() const { return counters_; }
};
} // namespace cellseed

