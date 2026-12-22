#include "cellseed/scheduler.hpp"
#include <algorithm>

namespace cellseed {
std::string_view name(ScheduleStop reason) {
    switch (reason) {
    case ScheduleStop::completed: return "completed";
    case ScheduleStop::budget: return "budget";
    case ScheduleStop::waiting: return "waiting";
    case ScheduleStop::ppu_fault: return "ppu-fault";
    case ScheduleStop::spu_fault: return "spu-fault";
    case ScheduleStop::bad_config: return "bad-config";
    }
    return "unknown";
}

std::string_view name(WorkerState state) {
    switch (state) {
    case WorkerState::waiting: return "waiting";
    case WorkerState::runnable: return "runnable";
    case WorkerState::finished: return "finished";
    case WorkerState::faulted: return "faulted";
    }
    return "unknown";
}
namespace {
bool valid_gate(const Memory& ram, const std::optional<StartGate>& gate) {
    return !gate || ((gate->address & 3u) == 0 && ram.covers(gate->address, 4));
}
WorkerReport initial(const std::optional<StartGate>& gate) {
    return {gate ? WorkerState::waiting : WorkerState::runnable, std::nullopt};
}
}

CooperativePair::CooperativePair(Memory& ram, Ppu& ppu, Spu& spu, ScheduleOptions options)
    : ram_(ram), ppu_(ppu), spu_(spu), channels_(ram, spu), opts_(options),
      ppu_report_(initial(opts_.ppu_gate)), spu_report_(initial(opts_.spu_gate)),
      valid_(opts_.quantum != 0 && &ram != &spu.local &&
             valid_gate(ram, opts_.ppu_gate) && valid_gate(ram, opts_.spu_gate)) {}

void CooperativePair::refresh_gates() {
    const auto refresh = [&](WorkerReport& worker, const std::optional<StartGate>& gate) {
        if (worker.state == WorkerState::waiting && gate && ram_.read(gate->address, 4) == gate->expected) {
            worker.state = WorkerState::runnable;
        }
    };
    refresh(ppu_report_, opts_.ppu_gate);
    refresh(spu_report_, opts_.spu_gate);
}

ScheduleResult CooperativePair::report(ScheduleStop why, std::uint64_t retired) const {
    return {why, retired, ppu_report_, spu_report_};
}

ScheduleResult CooperativePair::run(std::uint64_t budget) {
    using W = WorkerState;
    using S = ScheduleStop;
    // RAM should remain the same object and size while scheduled. Revalidate before
    // use so a caller replacing its storage cannot cause an out-of-range gate read.
    if (!valid_ || !valid_gate(ram_, opts_.ppu_gate) || !valid_gate(ram_, opts_.spu_gate)) return report(S::bad_config, 0);
    std::uint64_t retired = 0;
    for (;;) {
        if (ppu_report_.state == W::faulted) return report(S::ppu_fault, retired);
        if (spu_report_.state == W::faulted) return report(S::spu_fault, retired);
        if (ppu_report_.state == W::finished && spu_report_.state == W::finished) return report(S::completed, retired);
        if (retired == budget) return report(S::budget, retired);

        // A per-call budget may cut a quantum short. Keep the same worker and unused
        // quantum on resumption, giving the same guest ordering as an uninterrupted run.
        if (!active_) {
            refresh_gates();
            const bool ppu_ready = ppu_report_.state == W::runnable;
            const bool spu_ready = spu_report_.state == W::runnable;
            if (!ppu_ready && !spu_ready) return report(S::waiting, retired);
            active_ = ppu_ready && (!spu_ready || next_ == Kind::ppu) ? Kind::ppu : Kind::spu;
            slice_left_ = opts_.quantum;
        }

        const bool ppu_active = *active_ == Kind::ppu;
        const auto limit = std::min(slice_left_, budget - retired);
        const auto result = ppu_active ? ppu_.run(ram_, limit) : channels_.run(limit);
        retired += result.retired;
        slice_left_ -= result.retired;
        if (result.reason != Stop::budget) {
            auto& report = ppu_active ? ppu_report_ : spu_report_;
            const bool done = result.reason == (ppu_active ? Stop::syscall : Stop::signal);
            report = {done ? W::finished : W::faulted, result};
        }
        if (slice_left_ == 0 || result.reason != Stop::budget) {
            next_ = ppu_active ? Kind::spu : Kind::ppu;
            active_.reset();
        }
    }
}
} // namespace cellseed

