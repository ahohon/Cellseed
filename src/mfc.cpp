#include "cellseed/mfc.hpp"
#include <stdexcept>

namespace cellseed {
namespace {
constexpr unsigned mfc_lsa = 16, mfc_eah = 17, mfc_eal = 18, mfc_size = 19,
                   mfc_tag = 20, mfc_cmd = 21, mfc_wrtagmask = 22,
                   mfc_wrtagupdate = 23, mfc_rdtagstat = 24;
constexpr std::uint32_t cmd_get = 0x0040, cmd_put = 0x0020;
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
    if (ch != mfc_rdtagstat) return fail(MfcFault::wrong_channel, ch);
    if (!status_) return fail(MfcFault::no_status, ch);
    value = *status_;
    status_.reset();
    return true;
}

Result MfcChannels::run(std::uint64_t budget) {
    fault_.reset();
    return spu_.run_with_channels(budget, this);
}
} // namespace cellseed

