#pragma once
#include "qa_cases_044.hpp"
namespace qa045 {
using Case = qa044::Case;
// Preserve every prior case, then append independent 0.45 checks.
inline const std::vector<Case> cases = []{
    auto out = qa044::cases;
    const std::vector<Case> added = {
        {"spu-insertion-controls", 0, {"qa/spu_controls_045_tests"}, {"SPU insertion controls: 27713 cases passed (all I7, addresses, aliases, full state)"}, {}, true},
        {"ppu-worker-memory", 0, {"qa/ppu_worker_memory_tests"}, {"worker memory: guarded 4 KiB stack, bounded TLS, NX, rollback and reallocation passed"}, {}, true},
        {"thread-tls-complete", 0, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-normal.elf", "1000"}, {"stop=guest-exit retired=120 parent=67 worker=53 creates=1 joins=1 blocked_joins=1 exits=1", "id=0x1000002 join=0x47 shared=0x2222 worker_stack=0xd0102000 stack_live=0", "tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x2222 worker_final_bss=0x4444 worker_tls_live=0 guards=1"}, {}, true},
        {"thread-tls-complete-slice-1", 0, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-normal.elf", "1000", "1"}, {"stop=guest-exit retired=120 parent=67 worker=53 creates=1 joins=1 blocked_joins=1 exits=1", "id=0x1000002 join=0x47 shared=0x2222 worker_stack=0xd0102000 stack_live=0", "tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x2222 worker_final_bss=0x4444 worker_tls_live=0 guards=1"}, {}, true},
        {"thread-tls-complete-slice-7", 0, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-normal.elf", "1000", "7"}, {"stop=guest-exit retired=120 parent=67 worker=53 creates=1 joins=1 blocked_joins=1 exits=1", "id=0x1000002 join=0x47 shared=0x2222 worker_stack=0xd0102000 stack_live=0", "tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x2222 worker_final_bss=0x4444 worker_tls_live=0 guards=1"}, {}, true},
        {"thread-tls-complete-slice-19", 0, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-normal.elf", "1000", "19"}, {"stop=guest-exit retired=120 parent=67 worker=53 creates=1 joins=1 blocked_joins=1 exits=1", "id=0x1000002 join=0x47 shared=0x2222 worker_stack=0xd0102000 stack_live=0", "tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x2222 worker_final_bss=0x4444 worker_tls_live=0 guards=1"}, {}, true},
        {"thread-tls-bad-descriptor", 1, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-bad-descriptor.elf", "1000"}, {"stop=model-limit retired=34 parent=34 worker=0 creates=0 joins=0 blocked_joins=0 exits=0", "id=0x1122334455667788 join=0x8877665544332211 shared=0x0 worker_stack=0x0 stack_live=0", "tls main=0x1111 main_bss=0x3333 worker_init=0x0 worker_init_bss=0x0 worker_final=0x0 worker_final_bss=0x0 worker_tls_live=0 guards=1"}, {}, true},
        {"thread-tls-detached", 1, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-detached.elf", "1000"}, {"stop=model-limit retired=34 parent=34 worker=0 creates=0 joins=0 blocked_joins=0 exits=0", "id=0x1122334455667788 join=0x8877665544332211 shared=0x0 worker_stack=0x0 stack_live=0", "tls main=0x1111 main_bss=0x3333 worker_init=0x0 worker_init_bss=0x0 worker_final=0x0 worker_final_bss=0x0 worker_tls_live=0 guards=1"}, {}, true},
        {"thread-tls-worker-fault", 1, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-worker-fault.elf", "1000"}, {"stop=worker-fault retired=98 parent=47 worker=51 creates=1 joins=0 blocked_joins=1 exits=0", "id=0x1000002 join=0x8877665544332211 shared=0x2222 worker_stack=0xd0102000 stack_live=1", "tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x0 worker_final_bss=0x0 worker_tls_live=1 guards=1"}, {}, true},
        {"thread-tls-bad-tls", 2, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-bad-tls.elf", "1000"}, {"own compact TLS fixture load/import"}, {}, true},
        {"thread-tls-budget", 1, {"qa/inspect_ppu_thread_tls", "qa/thread-tls-normal.elf", "80"}, {"stop=budget retired=80 parent=47 worker=33 creates=1 joins=0 blocked_joins=1 exits=0", "id=0x1000002 join=0x8877665544332211 shared=0x2222 worker_stack=0xd0102000 stack_live=1", "tls main=0x1111 main_bss=0x3333 worker_init=0x1234 worker_init_bss=0x0 worker_final=0x0 worker_final_bss=0x0 worker_tls_live=1 guards=1"}, {}, true},
    };
    out.insert(out.end(), added.begin(), added.end());
    return out;
}();
}
