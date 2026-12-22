#pragma once
#include <string_view>
#include <vector>
namespace qa024 {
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
};
}
