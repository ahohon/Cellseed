#pragma once
#include "qa_cases_045.hpp"
namespace qa046 {
using Case = qa045::Case;
// Keep all 281 prior cases, plus original owned production LV2 and SPU checks.
inline const std::vector<Case> cases = []{
    auto out = qa045::cases;
    const std::vector<Case> added = {
        {"lv2-pair-complete", 0, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-normal.elf", "1000"}, {"prx.imports=3 supported=3", "stop=guest-exit pc=0x180c8 opcode=0x44000002 retired=203", "lv2.thread_pair main=117 worker=86 creates=1 joins=1 blocked_joins=1 exits=1 identities=2 worker_live=0 main_waiting=0", "prx.calls=4", "ppu.main_tls_initialized=1", "lv2.exit_status=0"}, {}, true},
        {"lv2-pair-worker-fault", 1, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-worker-fault.elf", "1000"}, {"prx.imports=3 supported=3", "stop=unsupported-instruction pc=0x1824c opcode=0x00000000 retired=181", "lv2.thread_pair main=97 worker=84 creates=1 joins=0 blocked_joins=1 exits=0 identities=2 worker_live=1 main_waiting=1", "prx.calls=4", "ppu.main_tls_initialized=1"}, {}, true},
        {"lv2-pair-worker-unsupported", 1, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-worker-unsupported.elf", "1000"}, {"prx.imports=3 supported=3", "stop=unhandled-syscall pc=0x18250 opcode=0x44000002 retired=183", "lv2.thread_pair main=97 worker=86 creates=1 joins=0 blocked_joins=1 exits=0 identities=2 worker_live=1 main_waiting=1", "prx.calls=4", "ppu.main_tls_initialized=1", "lv2.unhandled_id=85"}, {}, true},
        {"lv2-pair-detached", 1, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-detached.elf", "1000"}, {"prx.imports=3 supported=3", "stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=84", "lv2.thread_pair main=84 worker=0 creates=0 joins=0 blocked_joins=0 exits=0 identities=1 worker_live=0 main_waiting=0", "prx.calls=3", "prx.fault=sysPrxForUser:0x24a1ea07", "ppu.main_tls_initialized=1"}, {}, true},
        {"lv2-pair-bad-descriptor", 1, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-bad-descriptor.elf", "1000"}, {"prx.imports=3 supported=3", "stop=model-limit pc=0x1ff0028 opcode=0x44000002 retired=84", "lv2.thread_pair main=84 worker=0 creates=0 joins=0 blocked_joins=0 exits=0 identities=1 worker_live=0 main_waiting=0", "prx.calls=3", "prx.fault=sysPrxForUser:0x24a1ea07", "ppu.main_tls_initialized=1"}, {}, true},
        {"lv2-pair-bad-tls", 1, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-bad-tls.elf", "1000"}, {"unsupported CELL_LV2 TLS template"}, {}, true},
        {"lv2-pair-bad-tls-args", 1, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-bad-tls-args.elf", "1000"}, {"prx.imports=3 supported=3", "stop=model-limit pc=0x1ff0008 opcode=0x44000002 retired=17", "lv2.thread_pair main=17 worker=0 creates=0 joins=0 blocked_joins=0 exits=0 identities=0 worker_live=0 main_waiting=0", "prx.calls=1", "prx.fault=sysPrxForUser:0x744680a2", "ppu.main_tls_initialized=0"}, {}, true},
        {"lv2-pair-join-bad-output", 1, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-join-bad-output.elf", "1000"}, {"prx.imports=3 supported=3", "stop=model-limit pc=0x18074 opcode=0x44000002 retired=110", "lv2.thread_pair main=97 worker=13 creates=1 joins=0 blocked_joins=0 exits=0 identities=1 worker_live=1 main_waiting=0", "prx.calls=3", "ppu.main_tls_initialized=1"}, {}, true},
        {"lv2-pair-budget", 1, {"cellseed", "--lv2-cell-page-thread-pair", "qa/lv2-pair-normal.elf", "140"}, {"prx.imports=3 supported=3", "stop=budget pc=0x18078 opcode=0x00000000 retired=140", "lv2.thread_pair main=97 worker=43 creates=1 joins=0 blocked_joins=1 exits=0 identities=2 worker_live=1 main_waiting=1", "prx.calls=4", "ppu.main_tls_initialized=1"}, {}, true},
        {"lv2-pair-default-refusal", 1, {"cellseed", "--lv2-cell-page", "qa/lv2-pair-normal.elf", "1000"}, {"prx.imports=3 supported=2", "stop=unhandled-import pc=0x1ff0028 opcode=0x44000002 retired=84", "prx.calls=3", "prx.unhandled=sysPrxForUser:0x24a1ea07", "ppu.main_tls_initialized=1"}, {}, true},
        {"lv2-pair-memory-schedule", 0, {"qa/lv2_thread_pair_tests", "qa/lv2-pair-normal.elf", "qa/lv2-pair-worker-fault.elf", "qa/lv2-pair-worker-unsupported.elf", "qa/lv2-pair-detached.elf"}, {"lv2 thread pair memory/schedule checks=2168 PASS"}, {}, true},
        {"spu-elf-unit", 0, {"qa/spu_elf_tests"}, {"8/8 SPU ELF and call/return cases passed"}, {}, true},
        {"spu-rotate-register-unit", 0, {"qa/spu_longjmp_ops"}, {"SPU ROTQBY: 1280 full-state cases passed (step/run, all counts, aliases)", "SPU six-op regression: all FSMBI masks, all I7/I10 fields, aliases and overflow passed"}, {}, true},
        {"spu-note-plain", 0, {"cellseed", "--spu-elf", "qa/spu-note-plain.elf"}, {"stop=stop-and-signal pc=0x11c opcode=0x00002123 retired=7 signal=8483", "spu.r3=12,13,14,15"}, {}, true},
        {"spu-note-budget", 1, {"cellseed", "--spu-elf", "qa/spu-note-plain.elf", "2"}, {"stop=budget pc=0x10c opcode=0x00000000 retired=2", "spu.r3=7,8,9,10"}, {}, true},
        {"spu-note-invalid-program-header", 1, {"cellseed", "--spu-elf", "qa/spu-note-malformed-program-note.elf"}, {"spu-elf: unsupported program header or flags (index 1)"}, {}, true},
        {"spu-note-strict-legacy-refusal", 1, {"cellseed", "--spu-elf", "qa/spu-note-legacy.elf"}, {"spu-elf: unsupported section type or attributes (index 1)"}, {}, true},
        {"spu-note-legacy-opt-in", 0, {"cellseed", "--spu-elf-legacy-name", "qa/spu-note-legacy.elf"}, {"stop=stop-and-signal pc=0x11c opcode=0x00002123 retired=7 signal=8483", "spu.r3=12,13,14,15"}, {}, true},
        {"spu-note-invalid-legacy-byte", 1, {"cellseed", "--spu-elf-legacy-name", "qa/spu-note-invalid-byte.elf"}, {"spu-elf: unsupported section type or attributes (index 1)"}, {}, true},
        {"spu-note-raw-refusal", 1, {"cellseed", "--spu", "qa/spu-note-plain.elf"}, {"stop=unsupported-instruction pc=0x0 opcode=0x7f454c46 retired=0"}, {}, true},
    };
    out.insert(out.end(), added.begin(), added.end());
    return out;
}();
}
