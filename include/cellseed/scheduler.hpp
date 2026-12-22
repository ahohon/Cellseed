#pragma once

#include "cellseed/mfc.hpp"
#include <optional>

namespace cellseed {
enum class WorkerState { waiting, runnable, finished, faulted };
enum class ScheduleStop { completed, budget, waiting, ppu_fault, spu_fault, bad_config };
struct StartGate {
    std::uint64_t address;   // aligned big-endian word in shared guest RAM
    std::uint32_t expected;  // once matched, the worker stays enabled
};
struct ScheduleOptions {
    std::uint64_t quantum = 1;
    std::optional<StartGate> ppu_gate;
    std::optional<StartGate> spu_gate;
};
struct WorkerReport {
    WorkerState state;
    std::optional<Result> terminal;
};
struct ScheduleResult {
    ScheduleStop reason;
    std::uint64_t retired; // both workers combined, only for this invocation
    WorkerReport ppu, spu;
};
[[nodiscard]] std::string_view name(ScheduleStop reason);
[[nodiscard]] std::string_view name(WorkerState state);

// Single-threaded test scheduler, not LV2. Does not initialize guest programs.
// The RAM and both interpreters must outlive the scheduler.
class CooperativePair {
    enum class Kind { ppu, spu };
    Memory& ram_;
    Ppu& ppu_;
    Spu& spu_;
    MfcChannels channels_;
    const ScheduleOptions opts_;
    WorkerReport ppu_report_, spu_report_;
    bool valid_;
    std::optional<Kind> active_;
    Kind next_ = Kind::ppu;
    std::uint64_t slice_left_ = 0;

    [[nodiscard]] ScheduleResult report(ScheduleStop why, std::uint64_t retired) const;
    void refresh_gates();
public:
    CooperativePair(Memory& ram, Ppu& ppu, Spu& spu, ScheduleOptions options);
    [[nodiscard]] ScheduleResult run(std::uint64_t budget);
    [[nodiscard]] MfcCounters mfc_counters() const { return channels_.counters(); }
    [[nodiscard]] const std::optional<MfcDiagnostic>& mfc_fault() const { return channels_.fault(); }
};
} // namespace cellseed

