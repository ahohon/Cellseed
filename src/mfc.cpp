#include "cellseed/mfc.hpp"

namespace cellseed {
namespace {
constexpr unsigned mfc_lsa = 16, mfc_eah = 17, mfc_eal = 18, mfc_size = 19,
                   mfc_tag = 20, mfc_cmd = 21, mfc_wrtagmask = 22,
                   mfc_wrtagupdate = 23, mfc_rdtagstat = 24;
constexpr std::uint32_t cmd_get = 0x0040, cmd_put = 0x0020;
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

