#include "cellseed/scheduler.hpp"

#include <cstdlib>
#include <iostream>

using namespace cellseed;
namespace {
using W = WorkerState;
using S = ScheduleStop;
#define REQUIRE(expr) do { if (!(expr)) { std::cerr << __FILE__ << ':' << __LINE__ << ": " #expr << '\n'; std::abort(); } } while (false)

void code(Memory& mem, std::initializer_list<std::uint32_t> words) {
    unsigned addr = 0;
    for (const auto w : words) {
        mem.write(addr, 4, w);
        addr += 4;
    }
}

void strict_turn_order_and_quantum_persistence() {
    Memory ram(64);
    Ppu ppu;
    Spu spu;
    code(ram, {0x38630001u, 0x38630001u, 0x38630001u, 0x44000002u});
    code(spu.local, {0x1c004183u, 0x1c004183u, 0x1c004183u, 0x21u});
    CooperativePair schedule(ram, ppu, spu, {2, {}, {}});
    auto r = schedule.run(1);
    REQUIRE(r.reason == S::budget && r.retired == 1 && ppu.pc == 4 && spu.pc == 0);
    r = schedule.run(1);
    REQUIRE(r.reason == S::budget && r.retired == 1 && ppu.pc == 8 && spu.pc == 0);
    r = schedule.run(1);
    REQUIRE(r.reason == S::budget && r.retired == 1 && ppu.pc == 8 && spu.pc == 4);
    r = schedule.run(1);
    REQUIRE(r.reason == S::budget && r.retired == 1 && ppu.pc == 8 && spu.pc == 8);
    r = schedule.run(2);
    REQUIRE(r.reason == S::budget && r.retired == 2 && r.ppu.state == W::finished && r.spu.state == W::runnable);
    r = schedule.run(2);
    REQUIRE(r.reason == S::completed && r.retired == 2 && r.spu.state == W::finished);
    REQUIRE((ppu.gpr[3] == 3 && spu.gpr[3] == Spu::Quad{3, 3, 3, 3}));
    REQUIRE(r.ppu.terminal && r.ppu.terminal->pc == 12 && r.spu.terminal && r.spu.terminal->detail == 0x21);
    REQUIRE(schedule.run(20).reason == S::completed && schedule.run(0).retired == 0);
}

void quiescence_and_one_shot_gate() {
    Memory ram(64);
    Ppu ppu;
    Spu spu;
    // Once PPU is enabled, write 0 back to its own gate; it must stay runnable.
    code(ram, {0x90600020u, 0x38630001u, 0x44000002u});
    code(spu.local, {0x21u});
    CooperativePair schedule(ram, ppu, spu, {1, StartGate{0x20, 1}, StartGate{0x24, 1}});
    auto r = schedule.run(8);
    REQUIRE(r.reason == S::waiting && r.retired == 0 && r.ppu.state == W::waiting && r.spu.state == W::waiting);
    ram.write(0x20, 4, 1);
    r = schedule.run(8);
    REQUIRE(r.reason == S::waiting && r.retired == 3 && r.ppu.state == W::finished && r.spu.state == W::waiting);
    REQUIRE(ram.read(0x20, 4) == 0 && ppu.gpr[3] == 1);
    ram.write(0x24, 4, 1);
    r = schedule.run(8);
    REQUIRE(r.reason == S::completed && r.retired == 1 && r.spu.state == W::finished);
}

void invalid_configuration_cannot_execute_guest_code() {
    Memory ram(64);
    Ppu ppu;
    Spu spu;
    code(ram, {0x38600064u, 0x44000002u});
    for (auto options : {ScheduleOptions{0, {}, {}}, ScheduleOptions{1, StartGate{61, 0}, {}},
                         ScheduleOptions{1, {}, StartGate{64, 0}}}) {
        CooperativePair schedule(ram, ppu, spu, options);
        const auto r = schedule.run(5);
        REQUIRE(r.reason == S::bad_config && r.retired == 0 && ppu.pc == 0 && spu.pc == 0 && ppu.gpr[3] == 0);
    }
    CooperativePair aliased(spu.local, ppu, spu, {1, {}, {}});
    REQUIRE(aliased.run(2).reason == S::bad_config);
}

void ppu_fault_is_fail_fast() {
    Memory ram(64);
    Ppu ppu;
    Spu spu;
    code(ram, {0xffffffffu});
    CooperativePair schedule(ram, ppu, spu, {2, {}, {}});
    const auto r = schedule.run(30);
    REQUIRE(r.reason == S::ppu_fault && r.retired == 0 && r.ppu.state == W::faulted && r.spu.state == W::runnable);
    REQUIRE(r.ppu.terminal && r.ppu.terminal->pc == 0 && r.ppu.terminal->reason == Stop::unsupported);
    REQUIRE(spu.pc == 0 && schedule.run(30).retired == 0);
}

void spu_fault_preserves_other_worker_and_channel_diagnostic() {
    Memory ram(64);
    Ppu ppu;
    Spu spu;
    code(ram, {0x38630001u, 0x48000000u});
    code(spu.local, {0x01a00c03u}); // rdch $3,24; no status update was requested
    CooperativePair schedule(ram, ppu, spu, {1, {}, {}});
    const auto r = schedule.run(30);
    REQUIRE(r.reason == S::spu_fault && r.retired == 1 && r.ppu.state == W::runnable && r.spu.state == W::faulted);
    REQUIRE(r.spu.terminal && r.spu.terminal->reason == Stop::channel_fault && r.spu.terminal->detail == 24);
    REQUIRE(schedule.mfc_fault() && schedule.mfc_fault()->kind == MfcFault::no_status);
    REQUIRE(ppu.pc == 4 && spu.pc == 0 && schedule.run(30).retired == 0);
}

void busy_guest_respects_budget_after_other_guest_stops() {
    Memory ram(64);
    Ppu ppu;
    Spu spu;
    code(ram, {0x48000000u});
    code(spu.local, {0x21u});
    CooperativePair schedule(ram, ppu, spu, {3, {}, {}});
    auto r = schedule.run(4);
    REQUIRE(r.reason == S::budget && r.retired == 4 && r.ppu.state == W::runnable && r.spu.state == W::finished);
    r = schedule.run(101);
    REQUIRE(r.reason == S::budget && r.retired == 101 && ppu.pc == 0 && spu.pc == 4);
}
}

int main() {
    strict_turn_order_and_quantum_persistence();
    quiescence_and_one_shot_gate();
    invalid_configuration_cannot_execute_guest_code();
    ppu_fault_is_fail_fast();
    spu_fault_preserves_other_worker_and_channel_diagnostic();
    busy_guest_respects_budget_after_other_guest_stops();
    std::cout << "6/6 scheduler cases passed\n";
}

