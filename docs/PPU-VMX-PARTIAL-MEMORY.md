# Cell PPE partial vector memory operations

The IBM *PowerPC Microprocessor Family: Vector/SIMD Multimedia Extension
Technology Programming Environments Manual*, v2.07c, 26 October 2006,
[sections 3.1.4.3–4, tables 4-15/4-17 and pp.123–126, 138–141](https://arcb.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/vector_simd_pem_v_2.07c_26Oct2006_cell.pdf)
specifies the Cell-specific LVLX/LVRX and STVLX/STVRX instructions and
Last hint forms LVLXL/LVRXL/STVLXL/STVRXL. The eight X-form XO fields are
519/551/647/679 and 775/807/903/935 respectively. The final encoding
bit is reserved. The Last variants differ only by a cache hint, not
modelled by the existing cacheless interpreter.

The indexed EA uses the literal-zero base for RA0, and otherwise 64-bit
modular addition of RA and RB. For unaligned EA the left instruction
transfers from EA to the end of its naturally aligned 16-byte block,
using the low-index bytes of the vector. The right instruction transfers
from the beginning of that block up to, but excluding, EA, using the
high-index vector bytes. Load clears the unfilled vector positions. A
right operation at an aligned EA has no storage bytes; a load then
produces zero and a store changes nothing. No implicit whole-vector
load or store of untouched bytes. The entire nonempty backed span is
validated before any write, via the existing Memory copy path (including
read-only sparse image refusal). Reserved or unbacked spans do not
change registers, memory or PC. This is the existing single-interpreter
memory model, not cache/TLB timing or hardware exception calibration.

## Independent tests

`make test-ppu-vmx-partial-memory` compares step and run(1) against a
memory-order independent byte oracle with all 16 alignments and all
architecturally reachable RA/RB combinations (identical nonzero
registers have only even EAs). The direct cases include rotating vector
register identities, full-state comparisons, RA0/RB0, wraparound,
nonempty inaccessible addresses, empty right addressing, final-bit
rejection before invalid memory, sparse read-only/writable destinations,
and short backing. 129088 valid, 16440 reserved, 44 atomic memory faults,
12 empty right, 256 sparse, 8 short backing; 29611320 checks. Full flat
memory snapshots on both execution entry points. No existing instructions
or loader policies weakened.

## Authentic static opcode witness and original-chain regression

The original public `ppu_vpu.ppu.elf` (PS3autotests revision
[b5cff063354cbfaa8027621f39561e4a2a1543dc](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/ppu_vpu),
156812 bytes, SHA-256 `06d99e76b1dabcc56c8d72139898055f8584e42dec915072cb387837d47b69b4`)
contains all eight opcodes in its later static code. Actual first words
with the manual's Cell-specific names:

| PC | BE word | Instruction |
|---|---|---|
| 0x17664 | 0x7c095c0e | LVLX |
| 0x1770c | 0x7c095e0e | LVLXL |
| 0x177b4 | 0x7c095c4e | LVRX |
| 0x1785c | 0x7c095e4e | LVRXL |
| 0x17c0c | 0x7c095d0e | STVLX |
| 0x17cb0 | 0x7c095f0e | STVLXL |
| 0x17d54 | 0x7c095d4e | STVRX |
| 0x17df8 | 0x7c095f4e | STVRXL |

Before and after this change the original strict VPU execution (3 billion
budget, explicit large-TTY summary) stops naturally at finite VREFP,
PC 0x15d6c opcode 0x1000010a, retired 1581125203, 2924270 imports, TTY
8093799 bytes. The whole emitted CLI summary (including bounded preview)
is identical, but independent expected-data bytes were not compared in
this run. VREFP remains strict without measured hardware coefficient
calibration. The eight later static opcodes have independent direct
architectural tests and were **not reached in the original run**. No
full original conformance exit or actual game advance is claimed.
