#pragma once
#include "qa_cases_060.hpp"
namespace qa061 {
using Case=qa060::Case;
inline const std::vector<Case> cases=[] {auto out=qa060::cases;
 const std::vector<Case> added={
    {"spu-orx-079", 0, {"qa/spu_orx_079"}, {"SPU ORX: 82944 accepted independent four-word vectors; 32512 reserved nonzero field atomic refusals; complete GPR/FPSCR/PC/LS step/run/zero-budget, all register identities and aliases"}, {}, true},
    {"spu-nand-080", 0, {"qa/spu_nand_080"}, {"SPU NAND: 116096 independent accepted four-word truth-table vectors; all 128 bits, all five alias partitions, all register identity pairs; complete GPR/FPSCR/PC/LS step/run/zero-budget"}, {}, true},
    {"spu-eqv-081", 0, {"qa/spu_eqv_081"}, {"SPU EQV: 116096 independent accepted four-word truth-table vectors; all 128 bits, all five alias partitions, all register identity pairs; complete GPR/FPSCR/PC/LS step/run/zero-budget"}, {}, true},
    {"spu-andhi-082", 0, {"qa/spu_andhi_082"}, {"SPU ANDHI: 1048576 independent eight-halfword vectors, all accepted; exhaustive immediates, halfword ranges in both roles, sign extension and lane independence, all register identities and aliases, complete GPR/FPSCR/PC/LS step/run; neighboring unimplemented encoding atomic refusal"}, {}, true},
    {"spu-orhi-083", 0, {"qa/spu_orhi_083"}, {"SPU ORHI: 1048576 independent eight-halfword vectors, all accepted; exhaustive immediates, halfword ranges in both roles, sign extension and lane independence, all register identities and aliases, complete GPR/FPSCR/PC/LS step/run; neighboring unimplemented encoding atomic refusal"}, {}, true},
    {"ppu-lwax-tests", 0, {"qa/ppu_lwax_tests"}, {"PPU LWAX 262144 signed/EA/alias vectors, 32768 reserved, 42 atomic memory faults; 1114238 full-state/memory checks"}, {}, true},
 }; out.insert(out.end(),added.begin(),added.end());return out;}();
}
