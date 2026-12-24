#include "cellseed/mfc.hpp"
#include <stdexcept>
#include <limits>

namespace cellseed {
namespace {
constexpr unsigned mfc_lsa = 16, mfc_eah = 17, mfc_eal = 18, mfc_size = 19,
                   mfc_tag = 20, mfc_cmd = 21, mfc_wrtagmask = 22,
                   mfc_wrtagupdate = 23, mfc_rdtagstat = 24;
constexpr std::uint32_t cmd_get = 0x0040, cmd_put = 0x0020;
}

MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile)
    : ram_(ram),spu_(spu),signal_only_(true),signal_config_(profile.config) {
    if(signal_config_>3)throw std::invalid_argument("signal configuration must be 0..3");
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile)
    : MfcChannels(ram,spu,SignalNotificationProfile{profile.config}) {
    // CBEA mailbox capacities: inbound four words, each outgoing mailbox one.
    // No class-2 IRQ mask/delivery and no generic MFC enabled by this profile.
    inbound_capacity_=4;outbound_capacity_=1;interrupt_capacity_=1;
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile,OwnedMappedDmaSetupProfile)
    : MfcChannels(ram,spu,profile) {
    if(!ram.owned_first_mmapper_range(Memory::mmapper_map_base,Memory::mmapper_object_bytes))
        throw std::invalid_argument("mapped DMA setup requires owned first mapping");
    owned_mapped_dma_setup_=true;
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile,OwnedMappedDmaSetupProfile)
    : MfcChannels(ram,spu,profile) {
    if(!ram.owned_first_mmapper_range(Memory::mmapper_map_base,Memory::mmapper_object_bytes))
        throw std::invalid_argument("mapped DMA setup requires owned first mapping");
    owned_mapped_dma_setup_=true;
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile,OwnedMappedDmaGetProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaSetupProfile{}) { owned_mapped_dma_get_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile,OwnedMappedDmaGetProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaSetupProfile{}) { owned_mapped_dma_get_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile,OwnedMappedDmaTagProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaGetProfile{}) { owned_mapped_dma_tag_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile,OwnedMappedDmaTagProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaGetProfile{}) { owned_mapped_dma_tag_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile,OwnedMappedDmaSecondGetProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaTagProfile{}) { owned_mapped_dma_second_get_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile,OwnedMappedDmaSecondGetProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaTagProfile{}) { owned_mapped_dma_second_get_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile,OwnedMappedDmaReturnPutProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaSecondGetProfile{}) { owned_mapped_dma_return_put_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile,OwnedMappedDmaReturnPutProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaSecondGetProfile{}) { owned_mapped_dma_return_put_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile,OwnedMappedDmaResponsePutProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaReturnPutProfile{}) { owned_mapped_dma_response_put_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile,OwnedMappedDmaResponsePutProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaReturnPutProfile{}) { owned_mapped_dma_response_put_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile,OwnedMappedDmaSyncPutfProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaResponsePutProfile{}) { owned_mapped_dma_sync_putf_=true; }
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile,OwnedMappedDmaSyncPutfProfile)
    : MfcChannels(ram,spu,profile,OwnedMappedDmaResponsePutProfile{}) { owned_mapped_dma_sync_putf_=true; }
std::optional<MfcMappedTransferSpan> MfcChannels::owned_mapped_put_candidate() const noexcept {
    if(!owned_mapped_dma_return_put_||counters_.gets!=2||counters_.puts||owned_mapped_get_completed_!=2u||owned_mapped_tag_reads_!=2||status_||
       !owned_mapped_read_spans_[0]||!owned_mapped_read_spans_[1]||!lsa_||!eah_||!eal_||!size_||!tag_||*eah_||*size_!=16||*tag_!=1||(*lsa_|*eal_)&15u||
       !ram_.owned_first_mmapper_range(*eal_,16)||ram_.second_mmapper_backing_size()||&ram_==&spu_.local||
       spu_.local.size()!=Spu::local_size||spu_.local.has_sparse_image()||spu_.local.sparse_initial_tls_active()||!spu_.local.covers(*lsa_,16))return std::nullopt;
    const MfcMappedTransferSpan span{*eal_,*lsa_,16};const auto first=*owned_mapped_read_spans_[0];
    if(span!=*owned_mapped_read_spans_[1]||(span.ea<first.ea+first.bytes&&first.ea<span.ea+span.bytes))return std::nullopt;
    return span;
}
bool MfcChannels::authorize_owned_mapped_return_put(std::span<const MfcProtectedGuestSpan> protected_spans) noexcept {
    const auto span=owned_mapped_put_candidate();
    if(!span||owned_mapped_put_authorization_)return false;
    for(const auto& guard:protected_spans){
        if(!guard.bytes||guard.address>UINT64_MAX-guard.bytes||
           (span->ea<guard.address+guard.bytes&&guard.address<span->ea+span->bytes))return false;
    }
    owned_mapped_put_authorization_=span;return true;
}
std::optional<MfcMappedTransferSpan> MfcChannels::owned_mapped_response_candidate() const noexcept {
    if(!owned_mapped_dma_response_put_||counters_.gets!=2||counters_.puts!=1||owned_mapped_get_completed_!=2u||owned_mapped_tag_reads_!=2||status_||
       !owned_mapped_read_spans_[0]||!owned_mapped_read_spans_[1]||!lsa_||!eah_||!eal_||!size_||!tag_||*eah_||*size_!=4||*tag_!=1||(*lsa_|*eal_)&3u||
       !ram_.owned_first_mmapper_range(*eal_,4)||ram_.second_mmapper_backing_size()||&ram_==&spu_.local||
       spu_.local.size()!=Spu::local_size||spu_.local.has_sparse_image()||spu_.local.sparse_initial_tls_active()||!spu_.local.covers(*lsa_,4))return std::nullopt;
    const auto first=*owned_mapped_read_spans_[0],second=*owned_mapped_read_spans_[1];
    const MfcMappedTransferSpan span{*eal_,*lsa_,4};
    // The verified structure's response word is offset16 of its actual
    // first GET32. Sync at offset12 and all other words remain untouched.
    if(first.bytes!=32||!ram_.owned_first_mmapper_range(first.ea,first.bytes)||!spu_.local.covers(first.lsa,first.bytes)||
       span.ea!=first.ea+16||span.lsa!=first.lsa+16||(span.ea<second.ea+second.bytes&&second.ea<span.ea+span.bytes))return std::nullopt;
    try{if(ram_.read(first.ea+12,4)!=0u||spu_.local.read(span.lsa,4)!=1u)return std::nullopt;}catch(const std::exception&){return std::nullopt;}
    return span;
}
bool MfcChannels::authorize_owned_mapped_response_put(std::uint64_t owned_arg0,std::span<const MfcProtectedGuestSpan> protected_spans) noexcept {
    const auto span=owned_mapped_response_candidate();
    if(!span||owned_mapped_put_authorization_||owned_arg0!=owned_mapped_read_spans_[0]->ea)return false;
    for(const auto& guard:protected_spans){
        if(!guard.bytes||guard.address>UINT64_MAX-guard.bytes||
           (span->ea<guard.address+guard.bytes&&guard.address<span->ea+span->bytes))return false;
    }
    owned_mapped_put_authorization_=span;return true;
}
std::optional<MfcMappedTransferSpan> MfcChannels::owned_mapped_sync_candidate() const noexcept {
    // All supported commands finish synchronously before retirement: two
    // earlier tag1 PUTs necessarily precede this tag1 fenced PUT. No queue,
    // implicit status read, unrelated tag or generic PUTF is admitted.
    if(!owned_mapped_dma_sync_putf_||counters_.gets!=2||counters_.puts!=2||owned_mapped_get_completed_!=2u||owned_mapped_tag_reads_!=2||status_||
       !owned_mapped_read_spans_[0]||!owned_mapped_read_spans_[1]||!lsa_||!eah_||!eal_||!size_||!tag_||*eah_||*size_!=4||*tag_!=1||(*lsa_|*eal_)&3u||
       !ram_.owned_first_mmapper_range(*eal_,4)||ram_.second_mmapper_backing_size()||&ram_==&spu_.local||
       spu_.local.size()!=Spu::local_size||spu_.local.has_sparse_image()||spu_.local.sparse_initial_tls_active()||!spu_.local.covers(*lsa_,4))return std::nullopt;
    const auto first=*owned_mapped_read_spans_[0],second=*owned_mapped_read_spans_[1];
    const MfcMappedTransferSpan span{*eal_,*lsa_,4};
    if(first.bytes!=32||!ram_.owned_first_mmapper_range(first.ea,first.bytes)||!spu_.local.covers(first.lsa,first.bytes)||
       span.ea!=first.ea+12||span.lsa!=first.lsa+12||(span.ea<second.ea+second.bytes&&second.ea<span.ea+span.bytes))return std::nullopt;
    try{if(ram_.read(first.ea+12,4)!=0u||ram_.read(first.ea+16,4)!=1u||spu_.local.read(span.lsa,4)!=1u)return std::nullopt;}catch(const std::exception&){return std::nullopt;}
    return span;
}
bool MfcChannels::authorize_owned_mapped_sync_putf(std::uint64_t owned_arg0,std::span<const MfcProtectedGuestSpan> protected_spans) noexcept {
    const auto span=owned_mapped_sync_candidate();
    if(!span||owned_mapped_put_authorization_||owned_arg0!=owned_mapped_read_spans_[0]->ea)return false;
    for(const auto& guard:protected_spans){
        if(!guard.bytes||guard.address>UINT64_MAX-guard.bytes||
           (span->ea<guard.address+guard.bytes&&guard.address<span->ea+span->bytes))return false;
    }
    owned_mapped_put_authorization_=span;return true;
}
void MfcChannels::initialize_synchronized_decrementer(std::shared_ptr<const TimebaseReference> owner) {
    if(!owner)throw std::invalid_argument("synchronized decrementer requires explicit timebase owner");
    const auto now=owner->tick();
    // Public PS3 reference model: DEC synchronized to complement of TB
    // low word initially, and counts down one per shared tick thereafter.
    // The timer is running, event latches start empty. No calibration.
    decrementer_=DecrementerReferenceState{now,~static_cast<std::uint32_t>(now),true};
    shared_decrementer_timebase_=owner;
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalNotificationProfile profile,std::shared_ptr<const TimebaseReference> owner)
    : MfcChannels(ram,spu,profile) {initialize_synchronized_decrementer(owner);}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,SignalUserEventMailboxProfile profile,std::shared_ptr<const TimebaseReference> owner)
    : MfcChannels(ram,spu,profile) {initialize_synchronized_decrementer(owner);}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,DecrementerReferenceProfile profile)
    : ram_(ram),spu_(spu),decrementer_(DecrementerReferenceState{profile.initial_tick,profile.initial_value,profile.running}) {}
void MfcChannels::raise_decrementer_event() noexcept {
    auto& d=*decrementer_;d.pending=true;
    if(d.mask)d.event_count=true;
}
bool MfcChannels::host_advance_decrementer_timebase(std::uint64_t tick) noexcept {
    if(shared_decrementer_timebase_)return false;
    return advance_decrementer_timebase(tick);
}
bool MfcChannels::synchronize_shared_decrementer_timebase() noexcept {
    return shared_decrementer_timebase_&&advance_decrementer_timebase(shared_decrementer_timebase_->tick());
}
bool MfcChannels::advance_decrementer_timebase(std::uint64_t tick) noexcept {
    if(!decrementer_ || tick<decrementer_->tick)return false;
    auto& d=*decrementer_;const auto elapsed=tick-d.tick;
    if(d.running){
        // Next 0->0xffffffff boundary occurs after value+1 ticks. The
        // 64-bit distance covers 0xffffffff+1 without wrapping. Larger
        // jumps may cross multiple epochs; the event latch saturates at1.
        if(elapsed>=std::uint64_t{d.value}+1u)raise_decrementer_event();
        d.value-=static_cast<std::uint32_t>(elapsed);
    }
    d.tick=tick;return true;
}
std::optional<unsigned> MfcChannels::decrementer_channel_count(unsigned ch) const noexcept {
    if(!decrementer_)return std::nullopt;
    if(ch==0)return decrementer_->event_count?1u:0u;
    if(ch==1||ch==2||ch==7||ch==8||ch==11)return 1u;
    return std::nullopt;
}
std::optional<std::uint32_t> MfcChannels::pop_decrementer_event() noexcept {
    if(!decrementer_ || !decrementer_->event_count)return std::nullopt;
    auto& d=*decrementer_;d.event_count=false;
    return d.pending&&d.mask?decrementer_event_:0u;
}
bool MfcChannels::host_write_signal(unsigned index,std::uint32_t value) noexcept {
    if(!signal_only_||index>=signals_.size())return false;
    auto& signal=signals_[index];
    // Count is pending/not-pending, independent of whether the 32-bit value is zero.
    if(signal&&(signal_config_&(1u<<index)))signal=*signal|value;
    else signal=value;
    return true;
}
std::optional<std::uint32_t> MfcChannels::pop_signal(unsigned index) noexcept {
    if(!signal_only_||index>=signals_.size())return std::nullopt;
    const auto value=signals_[index];signals_[index].reset();return value;
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,InboundMailboxProfile profile)
    : ram_(ram),spu_(spu),inbound_capacity_(profile.capacity) {
    if(!inbound_capacity_||inbound_capacity_>max_inbound_capacity_)
        throw std::invalid_argument("inbound mailbox capacity must be 1..4");
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,OutboundMailboxProfile profile)
    : ram_(ram),spu_(spu),outbound_capacity_(profile.capacity) {
    if(!outbound_capacity_||outbound_capacity_>max_outbound_capacity_)
        throw std::invalid_argument("outbound mailbox capacity must be 1..4");
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,InboundMailboxProfile inbound,OutboundMailboxProfile outbound)
    : MfcChannels(ram,spu,inbound) {
    if(!outbound.capacity||outbound.capacity>max_outbound_capacity_)
        throw std::invalid_argument("outbound mailbox capacity must be 1..4");
    outbound_capacity_=outbound.capacity;
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,InterruptMailboxProfile profile)
    : ram_(ram),spu_(spu),interrupt_capacity_(profile.capacity) {
    if(!interrupt_capacity_||interrupt_capacity_>max_interrupt_capacity_)
        throw std::invalid_argument("interrupt mailbox capacity must be 1..4");
}
MfcChannels::MfcChannels(Memory& ram,Spu& spu,InboundMailboxProfile inbound,OutboundMailboxProfile outbound,
                         InterruptMailboxProfile interrupt)
    : MfcChannels(ram,spu,inbound,outbound) {
    if(!interrupt.capacity||interrupt.capacity>max_interrupt_capacity_)
        throw std::invalid_argument("interrupt mailbox capacity must be 1..4");
    interrupt_capacity_=interrupt.capacity;
}
void MfcChannels::refresh_class2_m() noexcept {
    // CBEA 21.5.3: M is a level source when the outbound interrupt
    // queue is nonempty. 21.7: status is sticky/W1C, one eligible
    // request per class-status-store epoch. Record requests only;
    // no packet routing, external device or PPE execution.
    if(interrupt_count_)class2_m_.status=true;
    if(class2_m_.status&&class2_m_.mask&&!class2_m_.request_issued){
        class2_m_.request_issued=true;
        if(class2_m_.request_count!=std::numeric_limits<std::uint64_t>::max())
            ++class2_m_.request_count;
    }
}
bool MfcChannels::push_interrupt_outbound(std::uint32_t value) noexcept {
    if(!interrupt_capacity_||interrupt_count_==interrupt_capacity_)return false;
    interrupt_outbound_[(interrupt_head_+interrupt_count_)%interrupt_capacity_]=value;
    ++interrupt_count_;
    refresh_class2_m();
    return true;
}
std::optional<std::uint32_t> MfcChannels::host_read_interrupt_outbound() noexcept {
    if(!interrupt_count_)return std::nullopt;
    const auto value=interrupt_outbound_[interrupt_head_];
    interrupt_head_=(interrupt_head_+1)%interrupt_capacity_;
    --interrupt_count_;
    return value; // host drain frees slot, M status is sticky
}
bool MfcChannels::host_set_class2_mailbox_mask(bool enabled) noexcept {
    if(!interrupt_capacity_)return false;
    class2_m_.mask=enabled;
    refresh_class2_m();
    return true;
}
bool MfcChannels::host_write_class2_mailbox_status(bool clear_m) noexcept {
    if(!interrupt_capacity_)return false;
    if(clear_m)class2_m_.status=false;
    class2_m_.request_issued=false;
    refresh_class2_m(); // nonempty level source reasserts after W1C
    return true;
}
bool MfcChannels::push_outbound(std::uint32_t value) noexcept {
    if(!outbound_capacity_||outbound_count_==outbound_capacity_)return false;
    outbound_[(outbound_head_+outbound_count_)%outbound_capacity_]=value;
    ++outbound_count_;
    return true;
}
std::optional<std::uint32_t> MfcChannels::host_read_outbound() noexcept {
    if(!outbound_count_)return std::nullopt;
    const auto value=outbound_[outbound_head_];
    outbound_head_=(outbound_head_+1)%outbound_capacity_;
    --outbound_count_;
    return value;
}
InboundWriteStatus MfcChannels::host_write_inbound(std::uint32_t value) noexcept {
    if(!inbound_capacity_)return InboundWriteStatus::disabled;
    if(inbound_count_==inbound_capacity_)return InboundWriteStatus::full;
    inbound_[(inbound_head_+inbound_count_)%inbound_capacity_]=value;
    ++inbound_count_;
    return InboundWriteStatus::accepted;
}
std::optional<std::uint32_t> MfcChannels::pop_inbound() noexcept {
    if(!inbound_count_)return std::nullopt;
    const auto value=inbound_[inbound_head_];
    inbound_head_=(inbound_head_+1)%inbound_capacity_;
    --inbound_count_;
    return value;
}

std::string_view name(MfcFault reason) {
    switch (reason) {
    case MfcFault::wrong_channel: return "unsupported-channel-or-direction";
    case MfcFault::missing_parameter: return "missing-command-parameter";
    case MfcFault::bad_tag_id: return "invalid-tag-id";
    case MfcFault::unsupported_command: return "unsupported-command-or-class";
    case MfcFault::unsupported_update: return "unsupported-tag-update";
    case MfcFault::unread_status: return "prior-tag-status-unread";
    case MfcFault::no_status: return "tag-status-not-ready";
    case MfcFault::dma_error: return "dma-error";
    }
    return "unknown";
}

bool MfcChannels::fail(MfcFault kind, unsigned ch, std::uint32_t value, DmaStatus status) noexcept {
    fault_ = MfcDiagnostic{kind, ch, value, status};
    return false;
}

bool MfcChannels::issue(std::uint32_t word) noexcept {
    // Explicit isolated GET-only model: one fully staged 32-byte transfer
    // (and separately opted-in second 16-byte transfer) from the real first
    // owned mapping into this SPU's flat LS. Do not widen Memory::copy_from.
    // Guest-visible status requires a separate completed-tag gate.
    if(owned_mapped_dma_return_put_&&(word==cmd_put||(owned_mapped_dma_sync_putf_&&word==0x22u))){
        const auto span=word==0x22u?owned_mapped_sync_candidate():
            (owned_mapped_dma_response_put_&&counters_.puts==1)?owned_mapped_response_candidate():owned_mapped_put_candidate();
        if(!span||span!=owned_mapped_put_authorization_)return fail(MfcFault::unsupported_command,mfc_cmd,word);
        std::array<std::uint8_t,16> staged{};
        // Both whole spans were validated; stage private LS bytes before
        // one exact guest memory copy. Generic mapped DMA stays denied.
        try {
            for(unsigned k=0;k<span->bytes;++k)staged[k]=std::uint8_t(spu_.local.read(span->lsa+k,1));
            ram_.copy(span->ea,std::span<const std::uint8_t>(staged).first(span->bytes));
        }catch(const std::exception&){return fail(MfcFault::dma_error,mfc_cmd,word,DmaStatus::ram_range);}
        lsa_.reset();eah_.reset();eal_.reset();size_.reset();tag_.reset();owned_mapped_put_authorization_.reset();
        owned_mapped_get_completed_=2u;++counters_.puts;return true;
    }
    if(owned_mapped_dma_get_){
        // Preserve the single-transfer default. The separate second-GET
        // profile admits one more epoch only once its first ALL status was
        // consumed; neither a pending query nor an unobserved GET can advance it.
        const bool second=owned_mapped_dma_second_get_&&counters_.gets==1&&
            owned_mapped_get_completed_==2u&&owned_mapped_tag_reads_==1&&!status_;
        if(word!=cmd_get || (owned_mapped_get_completed_&&!second))return fail(MfcFault::unsupported_command,mfc_cmd,word);
        if(!lsa_ || !eah_ || !eal_ || !size_ || !tag_)return fail(MfcFault::missing_parameter,mfc_cmd,word);
        if(*tag_!=1)return fail(MfcFault::bad_tag_id,mfc_cmd,word);
        const unsigned bytes=second?16u:32u;
        if(*size_!=bytes)return fail(MfcFault::dma_error,mfc_cmd,word,DmaStatus::bad_size);
        if((*lsa_|*eal_)&15u)return fail(MfcFault::dma_error,mfc_cmd,word,DmaStatus::bad_alignment);
        if(&ram_==&spu_.local)return fail(MfcFault::dma_error,mfc_cmd,word,DmaStatus::aliased_memory);
        if(*eah_ || ram_.second_mmapper_backing_size() || !ram_.owned_first_mmapper_range(*eal_,bytes))
            return fail(MfcFault::dma_error,mfc_cmd,word,DmaStatus::ram_range);
        if(spu_.local.size()!=Spu::local_size || spu_.local.has_sparse_image() || spu_.local.sparse_initial_tls_active() ||
           *lsa_>=Spu::local_size || bytes>Spu::local_size-*lsa_ || !spu_.local.covers(*lsa_,bytes))
            return fail(MfcFault::dma_error,mfc_cmd,word,DmaStatus::local_range);
        std::array<std::uint8_t,32> staged{};
        try {
            for(unsigned k=0;k<bytes;++k)staged[k]=std::uint8_t(ram_.read(std::uint64_t(*eal_)+k,1));
            spu_.local.copy(*lsa_,std::span<const std::uint8_t>(staged).first(bytes));
        }catch(const std::exception&){return fail(MfcFault::dma_error,mfc_cmd,word,DmaStatus::local_range);}
        if(owned_mapped_dma_return_put_)owned_mapped_read_spans_[static_cast<std::size_t>(counters_.gets)]=MfcMappedTransferSpan{*eal_,*lsa_,bytes};
        lsa_.reset();eah_.reset();eal_.reset();size_.reset();tag_.reset();
        owned_mapped_get_completed_=2u; // observed tag 1 completes only after copy
        ++counters_.gets;return true;
    }
    if (word != cmd_get && word != cmd_put) return fail(MfcFault::unsupported_command, mfc_cmd, word);
    if (!lsa_ || !eal_ || !size_ || !tag_) return fail(MfcFault::missing_parameter, mfc_cmd, word);
    const auto ea = std::uint64_t{eah_.value_or(0)} << 32 | *eal_;
    const bool get = word == cmd_get;
    const auto r = mfc_transfer(ram_, spu_, {get ? DmaDirection::get : DmaDirection::put, ea, *lsa_, *size_});
    if (!r) return fail(MfcFault::dma_error, mfc_cmd, word, r.status);
    lsa_.reset();
    eah_.reset();
    eal_.reset();
    size_.reset();
    tag_.reset();
    if (get) ++counters_.gets;
    else ++counters_.puts;
    return true;
}

bool MfcChannels::write(unsigned ch, std::uint32_t value) noexcept {
    if(decrementer_){
        auto& d=*decrementer_;
        // Only timer event bits are modeled. Unsupported masks/directions
        // reject atomically, no generic DMA, mailbox, interrupt delivery.
        if(ch==1||ch==2){
            if(value&~decrementer_event_)return fail(MfcFault::wrong_channel,ch,value);
            if(ch==1){d.mask=bool(value&decrementer_event_);if(d.mask&&d.pending)d.event_count=true;}
            else {
                if(value&decrementer_event_){d.pending=false;if(!d.mask)d.running=false;}
                if(d.mask&&d.pending)d.event_count=true;
            }
            return true;
        }
        if(ch==7){
            if(!(d.value&0x80000000u)&&(value&0x80000000u))raise_decrementer_event();
            d.value=value;d.running=true;return true;
        }
        if(!shared_decrementer_timebase_)return fail(MfcFault::wrong_channel,ch,value);
    }
    // CBEA 1.02 sections 9.3.3/9.3.5: select known completed tag1,
    // then one ALL (2) query per admitted GET. No fake completion before an actual GET,
    // no pending queue or arbitrary tag-mask admission in this profile.
    if(owned_mapped_dma_tag_ && (ch==mfc_wrtagmask||ch==mfc_wrtagupdate)){
        if(!ram_.owned_first_mmapper_range(Memory::mmapper_map_base,Memory::mmapper_object_bytes))
            return fail(MfcFault::dma_error,ch,value,DmaStatus::ram_range);
        if(status_)return fail(MfcFault::unread_status,ch,value);
        if(owned_mapped_get_completed_!=2u || owned_mapped_tag_reads_>=counters_.gets+counters_.puts)
            return fail(MfcFault::no_status,ch,value);
        if(ch==mfc_wrtagmask){
            if(value!=2u)return fail(MfcFault::unsupported_update,ch,value);
            mask_=value;return true;
        }
        if(mask_!=2u || value!=2u)return fail(MfcFault::unsupported_update,ch,value);
        status_=owned_mapped_get_completed_ & mask_;return true;
    }
    if(signal_only_ && !(owned_mapped_dma_setup_&&ch>=mfc_lsa&&ch<=mfc_tag) && !(owned_mapped_dma_get_&&ch==mfc_cmd))return fail(MfcFault::wrong_channel,ch,value);
    if(owned_mapped_dma_setup_ && !ram_.owned_first_mmapper_range(Memory::mmapper_map_base,Memory::mmapper_object_bytes))
        return fail(MfcFault::dma_error,ch,value,DmaStatus::ram_range);
    // A changed DMA parameter always invalidates an exact pre-issued PUT
    // authorization; the owner must re-check the real current transaction.
    if(owned_mapped_dma_return_put_&&ch>=mfc_lsa&&ch<=mfc_tag && (ch!=mfc_tag||value<32))owned_mapped_put_authorization_.reset();
    switch (ch) {
    case mfc_lsa: lsa_ = value; return true;
    case mfc_eah: eah_ = value; return true;
    case mfc_eal: eal_ = value; return true;
    case mfc_size: size_ = value; return true;
    case mfc_tag:
        if (value >= 32) return fail(MfcFault::bad_tag_id, ch, value);
        tag_ = value;
        return true;
    case mfc_cmd: return issue(value);
    case mfc_wrtagmask: mask_ = value; return true;
    case mfc_wrtagupdate:
        // Sync DMA finishes before the command write retires. There is no pending work.
        // This subset intentionally accepts only paired immediate/all requests.
        if (value != 0 && (value != 2 || mask_ == 0)) return fail(MfcFault::unsupported_update, ch, value);
        if (status_) return fail(MfcFault::unread_status, ch, value);
        status_ = mask_;
        return true;
    default: return fail(MfcFault::wrong_channel, ch, value);
    }
}

bool MfcChannels::read(unsigned ch, std::uint32_t& value) noexcept {
    if(decrementer_){
        if(ch==8){value=decrementer_->value;return true;}
        if(ch==11){value=decrementer_->mask?decrementer_event_:0u;return true;}
        if(!shared_decrementer_timebase_)return fail(MfcFault::wrong_channel,ch);
    }
    if(owned_mapped_dma_tag_&&ch==mfc_rdtagstat){
        if(!ram_.owned_first_mmapper_range(Memory::mmapper_map_base,Memory::mmapper_object_bytes))
            return fail(MfcFault::dma_error,ch,0,DmaStatus::ram_range);
        if(!status_ || *status_!=2u || owned_mapped_get_completed_!=2u || owned_mapped_tag_reads_>=counters_.gets+counters_.puts)
            return fail(MfcFault::no_status,ch);
        value=*status_;status_.reset();++owned_mapped_tag_reads_;return true;
    }
    if(signal_only_)return fail(MfcFault::wrong_channel,ch);
    if (ch != mfc_rdtagstat) return fail(MfcFault::wrong_channel, ch);
    if (!status_) return fail(MfcFault::no_status, ch);
    value = *status_;
    status_.reset();
    return true;
}

Result MfcChannels::run(std::uint64_t budget) {
    fault_.reset();
    if(shared_decrementer_timebase_&&!synchronize_shared_decrementer_timebase())
        return {Stop::model_limit,0,spu_.pc,0};
    return spu_.run_with_channels(budget, this);
}
} // namespace cellseed

