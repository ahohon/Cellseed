#pragma once
#include <string_view>
#include <vector>
namespace qa026 {
// No discovery or shell: each executable, expected exit, marker and argument
// is fixed here. Add a case only together with its build/packaging entry.
struct Case {
    const char* name;
    int expected_exit;
    std::vector<std::string_view> args; // first: executable relative to package
    std::vector<std::string_view> required;
    std::vector<std::string_view> forbidden;
};
inline const std::vector<Case> cases={
    {"ramfs-unit",0,{"qa/ram_output_tests"},{"6/6 RAM output unit cases passed"},{}},
    {"rsx-resources-unit",0,{"qa/rsx_resources_tests"},{"RSX resource checks: 99"},{}},
    {"rsx-idle-unit",0,{"qa/rsx_idle_context_tests"},{"RSX idle context checks: 7448"},{}},
    {"ppu-fp-vmx",0,{"qa/ppu_fp_vmx_tests"},{"PPU FP/VMX: 123537 cases passed (step/run, complete state, memory)"},{}},
    {"ppu-integer",0,{"qa/ppu_integer_tests"},{"PPU integer differential cases","fault checks passed"},{}},
    {"spu-single",0,{"qa/spu_single_ops"},{"SPU single: 428175 four-lane vectors passed","342540 compare, 85635 multiply; 3 unsupported rejected"},{}},
    {"spu-multiply",0,{"qa/spu_mul_ops"},{"SPU multiply: 121856 four-lane vectors passed; 3 adjacent opcodes rejected"},{}},
    {"menu-homebrew",0,{"qa/homebrew_test"},{"four fixed ELF routes","gates: OK"},{}},
    {"menu-demo",0,{"qa/model_test"},{"5 named demo routes","OK"},{}},
    {"ramfs-1m",0,{"cellseed","--lv2-ramfs","qa/ramfs-1m.elf"},{"stop=guest-exit ","exists=1 open=0 bytes=1048576 opens=1 writes=2 closes=1","lv2.exit_status=0"},{}},
    {"ramfs-1m-over",1,{"cellseed","--lv2-ramfs","qa/ramfs-1m-over.elf"},{"stop=model-limit ","exists=1 open=1 bytes=1048576 opens=1 writes=2 closes=0"},{"lv2.exit_status="}},
    {"rsx-resources",0,{"cellseed","--lv2-rsx-resources","qa/rsx-resources.elf"},{"stop=guest-exit ","lv2.exit_status=0"},{}},
    {"rsx-resources-disabled",1,{"cellseed","--lv2","qa/rsx-resources.elf"},{"stop=unhandled-syscall ","lv2.unhandled_id=675"},{"lv2.exit_status="}},
    {"rsx-resources-oob",1,{"cellseed","--lv2-rsx-resources","qa/rsx-oob.elf"},{"stop=memory-fault "},{"lv2.exit_status="}},
    {"rsx-resources-stale",1,{"cellseed","--lv2-rsx-resources","qa/rsx-stale.elf"},{"stop=memory-fault "},{"lv2.exit_status="}},
    {"rsx-resources-double-free",1,{"cellseed","--lv2-rsx-resources","qa/rsx-double-free.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"rsx-idle",0,{"cellseed","--lv2-rsx-idle-context","qa/rsx-idle-context.elf"},{"stop=guest-exit ","lv2.exit_status=0"},{}},
    {"rsx-idle-disabled",1,{"cellseed","--lv2-rsx-resources","qa/rsx-idle-context.elf"},{"stop=unhandled-syscall ","lv2.unhandled_id=670"},{"lv2.exit_status="}},
    {"rsx-idle-publish",1,{"cellseed","--lv2-rsx-idle-context","qa/rsx-idle-publish.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"rsx-idle-early-free",1,{"cellseed","--lv2-rsx-idle-context","qa/rsx-idle-early-free.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"rsx-idle-wait",1,{"cellseed","--lv2-rsx-idle-context","qa/rsx-idle-wait.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"rsx-idle-stale",1,{"cellseed","--lv2-rsx-idle-context","qa/rsx-idle-stale.elf"},{"stop=memory-fault "},{"lv2.exit_status="}},
    {"ppu-vmx-025",0,{"qa/ppu_vmx_025_tests"},{"PPU VMX 0.25: 62476 cases passed (multiply, sum, avg/extrema, compare, rotate/shift)"},{}},
    {"spu-fused",0,{"qa/spu_fused_ops"},{"SPU fused: 180217 four-lane vectors passed; 154870 add/sub, 25347 fused"},{}},
    {"rsx-mapped-unit",0,{"qa/rsx_mapped_fifo_tests"},{"RSX mapped FIFO checks: 235"},{}},
    {"rsx-mapped",0,{"cellseed","--lv2-rsx-mapped-fifo","qa/rsx-mapped-fifo.elf"},{"stop=guest-exit ","retired=193","rsx.mapped_fifo maps=2 unmaps=1 resets=1 publishes=2 nops=1 set_ref_packets=2","lv2.exit_status=0"},{}},
    {"rsx-mapped-disabled",1,{"cellseed","--lv2-rsx-idle-context","qa/rsx-mapped-fifo.elf"},{"stop=unhandled-syscall ","lv2.unhandled_id=672"},{"lv2.exit_status="}},
    {"rsx-mapped-hole",1,{"cellseed","--lv2-rsx-mapped-fifo","qa/rsx-mapped-hole.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"rsx-mapped-alias",1,{"cellseed","--lv2-rsx-mapped-fifo","qa/rsx-mapped-alias.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"rsx-mapped-bad-batch",1,{"cellseed","--lv2-rsx-mapped-fifo","qa/rsx-mapped-bad-batch.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"rsx-mapped-pinned",1,{"cellseed","--lv2-rsx-mapped-fifo","qa/rsx-mapped-pinned.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"rsx-mapped-unmapped",1,{"cellseed","--lv2-rsx-mapped-fifo","qa/rsx-mapped-unmapped.elf"},{"stop=model-limit "},{"lv2.exit_status="}},
    {"gcm-first",0,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first.elf"},{"stop=guest-exit ","retired=328","rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=1 nops=0 set_ref_packets=1","gcm.init=bounded-first-segment","irq_thread=0 renderer=0 frame=0","lv2.exit_status=0"},{}},
    {"gcm-first-observe",0,{"qa/gcm_first_segment_observer","qa/gcm-first.elf","--fixture"},{"NATURAL GCM first-segment return r3=0x0 output_after=0x60000000","no_irq=1 frame=0","NATURAL stop=guest-exit ","retired=328 imports=8 publications=1","checks=3933"},{}},
    {"gcm-first-disabled",1,{"cellseed","--lv2-cell-page","qa/gcm-first.elf"},{"stop=unhandled-import ","prx.unhandled=cellGcmSys:0x15bae46b","gcm.init=unimplemented"},{"lv2.exit_status=","gcm.init=bounded-first-segment"}},
    {"gcm-first-wrong-pages-observe",0,{"qa/gcm_first_segment_observer","qa/gcm-first-wrong-pages.elf","--fixture-invalid"},{"NATURAL stop=model-limit ","retired=31 imports=1 publications=0 import=cellGcmSys:0x15bae46b","checks=42"},{"NATURAL GCM first-segment return"}},
    {"gcm-first-preinit",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-preinit.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=0 unmaps=0 resets=0 publishes=0 nops=0 set_ref_packets=0"},{"lv2.exit_status=","gcm.init=bounded-first-segment"}},
    {"gcm-first-wrong-pages",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-wrong-pages.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=0 unmaps=0 resets=0 publishes=0 nops=0 set_ref_packets=0"},{"lv2.exit_status=","gcm.init=bounded-first-segment"}},
    {"gcm-first-bad-size",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-bad-size.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=0 unmaps=0 resets=0 publishes=0 nops=0 set_ref_packets=0"},{"lv2.exit_status=","gcm.init=bounded-first-segment"}},
    {"gcm-first-bad-output",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-bad-output.elf"},{"stop=memory-fault ","rsx.mapped_fifo maps=0 unmaps=0 resets=0 publishes=0 nops=0 set_ref_packets=0"},{"lv2.exit_status=","gcm.init=bounded-first-segment"}},
    {"gcm-first-io-output",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-io-output.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=0 unmaps=0 resets=0 publishes=0 nops=0 set_ref_packets=0"},{"lv2.exit_status=","gcm.init=bounded-first-segment"}},
    {"gcm-first-old-sdk",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-old-sdk.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=0 unmaps=0 resets=0 publishes=0 nops=0 set_ref_packets=0"},{"lv2.exit_status=","gcm.init=bounded-first-segment"}},
    {"gcm-first-repeat",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-repeat.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=0 nops=0 set_ref_packets=0","irq_thread=0 renderer=0 frame=0"},{"lv2.exit_status="}},
    {"gcm-first-bad-config",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-bad-config.elf"},{"stop=memory-fault ","rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=0 nops=0 set_ref_packets=0","irq_thread=0 renderer=0 frame=0"},{"lv2.exit_status="}},
    {"gcm-first-callback",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-callback.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=0 nops=0 set_ref_packets=0","gcm.callback=unsupported-segment-rollover","irq_thread=0 renderer=0 frame=0"},{"lv2.exit_status="}},
    {"gcm-first-flip",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-flip.elf"},{"stop=unhandled-import ","rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=0 nops=0 set_ref_packets=0","prx.unhandled=cellGcmSys:0x21397818","irq_thread=0 renderer=0 frame=0"},{"lv2.exit_status="}},
    {"gcm-first-bad-packet",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-bad-packet.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=0 nops=0 set_ref_packets=0","irq_thread=0 renderer=0 frame=0"},{"lv2.exit_status="}},
    {"gcm-first-over-current",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-over-current.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=0 nops=0 set_ref_packets=0","irq_thread=0 renderer=0 frame=0"},{"lv2.exit_status="}},
    {"gcm-first-over-segment",1,{"cellseed","--lv2-cell-page-gcm-first-segment","qa/gcm-first-over-segment.elf"},{"stop=model-limit ","rsx.mapped_fifo maps=1 unmaps=0 resets=1 publishes=0 nops=0 set_ref_packets=0","irq_thread=0 renderer=0 frame=0"},{"lv2.exit_status="}},
};
}
