#include "cellseed/demo_scheduler.hpp"
#include "cellseed/scheduler.hpp"

#include <algorithm>
#include <iostream>

namespace cellseed {
namespace {
constexpr auto wr(unsigned ca, unsigned rt) { return 0x21a0'0000u | (ca << 7) | rt; }
constexpr auto rd(unsigned ca, unsigned rt) { return 0x01a0'0000u | (ca << 7) | rt; }
constexpr auto il(unsigned rt, unsigned imm) { return 0x4080'0000u | (imm << 7) | rt; }
}

int demo_scheduler(std::uint64_t quantum, std::ostream& out, std::ostream& error) {
    Memory ram(0x200);
    Ppu ppu;
    Spu spu;
    constexpr std::array ppu_program {
        0x38600001u, 0x90600100u,       // li r3,1; stw r3,0x100(0)
        0x38600002u, 0x90600104u,
        0x38600003u, 0x90600108u,
        0x38600004u, 0x9060010cu,
        0x38600001u, 0x90600140u,       // publish ready=1
        0x80600150u, 0x2c030001u,       // load done; cmpwi r3,1
        0x4082fff8u,                   // bne -8, using ordinary guest polling
        0x80600120u,
        0x80800124u, 0x7c632214u,       // lwz r4; add r3,r3,r4
        0x80800128u, 0x7c632214u,
        0x8080012cu, 0x7c632214u,
        0x44000002u,                   // sc, the raw PPU harness stop
    };
    constexpr std::array spu_program {
        il(3, 0x100), wr(16, 3), wr(18, 3),          // LSA/EA, 16 bytes, tag 2
        il(4, 16), wr(19, 4), il(5, 2), wr(20, 5),
        il(6, 0x40), wr(21, 6),                       // GET
        il(7, 4), wr(22, 7), wr(23, 5), rd(24, 8),   // complete tag 2
        0x34000182u, 0x1c028102u, 0x24004182u,        // load quad, add ten, store at LS 0x110
        il(9, 0x110), wr(16, 9), il(10, 0x120), wr(18, 10),
        wr(19, 4), wr(20, 5), il(12, 0x20), wr(21, 12), // PUT result
        il(14, 0x160), il(15, 1),
        0x2400070fu,                                 // stqd $15,0($14)
        wr(16, 14), il(16, 0x150), wr(18, 16),
        wr(19, 7), wr(20, 5), wr(21, 12),            // PUT first 4 bytes, publish done=1
        0x00000077u,
    };
    for (unsigned i = 0; i != ppu_program.size(); ++i) ram.write(4 * i, 4, ppu_program[i]);
    for (unsigned i = 0; i != spu_program.size(); ++i) spu.local.write(4 * i, 4, spu_program[i]);

    CooperativePair schedule(ram, ppu, spu, {
        .quantum = quantum,
        .ppu_gate = std::nullopt,
        .spu_gate = StartGate{0x140, 1},
    });
    constexpr std::uint64_t total_limit = 100'000;
    std::uint64_t retired = 0;
    ScheduleResult r = schedule.run(0);
    // Pause and resume several times to exercise quantum persistence across host calls.
    while (retired < total_limit && r.reason == ScheduleStop::budget) {
        r = schedule.run(std::min(std::uint64_t{7}, total_limit - retired));
        retired += r.retired;
    }
    out << "schedule.stop=" << name(r.reason) << " ppu=" << name(r.ppu.state) << " spu=" << name(r.spu.state)
        << " retired=" << retired << " quantum=" << quantum << '\n';
    out << "mfc.get.commands=" << schedule.mfc_counters().gets << " mfc.put.commands="
        << schedule.mfc_counters().puts << " ppu.r3=" << ppu.gpr[3] << '\n';
    if (r.reason != ScheduleStop::completed) {
        if (const auto& f = schedule.mfc_fault()) error << "mfc.fault=" << name(f->kind) << " channel=" << f->channel << '\n';
        const auto report = [&](std::string_view worker, const WorkerReport& info) {
            if (info.terminal) {
                error << worker << ".stop=" << name(info.terminal->reason) << " pc=0x" << std::hex
                      << info.terminal->pc << " opcode=0x" << info.terminal->opcode << std::dec << '\n';
            }
        };
        report("ppu", r.ppu);
        report("spu", r.spu);
        return 1;
    }
    if (!r.spu.terminal || r.spu.terminal->detail != 0x77 || ppu.gpr[3] != 50 ||
        schedule.mfc_counters().gets != 1 || schedule.mfc_counters().puts != 2 ||
        spu.gpr[8] != Spu::Quad{4, 0, 0, 0} || ram.read(0x150, 4) != 1) return 1;
    for (unsigned i = 0; i < 4; ++i) {
        if (ram.read(0x100 + 4 * i, 4) != 1 + i || ram.read(0x120 + 4 * i, 4) != 11 + i) return 1;
    }
    return 0;
}
} // namespace cellseed

