# Explicit transform program state (delta 0.35)

Opt-in `--lv2-cell-page-gcm-transform-state` extends the narrow 0.33
raster-state transactional consumer. Previous profiles retain their
prior behavior. Only raw vertex program slot/address registers and complete
instruction uploads are admitted. No shader decoding, execution, raster
draw, surface clear, synchronization, flip, IRQ, present or frame.

Public references:
* [PSL1GHT commands_impl.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/librsx/commands_impl.h),
  LoadVertexProgramBlock constructs paired load/start register write, then
  incrementing upload-register packets of 4 words per instruction, up to 32
  words in a block.
* [RPCS3 method enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h):
  TRANSFORM_PROGRAM_LOAD 0x1e9c, START 0x1ea0, PROGRAM 0xb80 with 32-word
  method span.
* [RPCS3 NV4097 implementation](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/NV47/HW/nv4097.cpp)
  writes microcode into indexed instruction memory and advances load
  position by one per four words; [program_util.h](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/Program/program_util.h)
  specifies maximum 544 instruction slots in its model. [context.h](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/NV47/HW/context.h)
  stores 544*4 raw words.

Bounded state has optional load/start and 544 optional four-word
instructions, no guessed reset content. Admit load/start indices 0..543,
ordinary incrementing 1-or-2 register packets at 0x1e9c and single start
at 0x1ea0. Admit only complete 4..32-word incrementing upload blocks at
base 0xb80 and with explicit valid load, all slots inside bound. Cursor
advances per complete instruction; reaching one-past-end 544 requires a new
load before more uploads. Reject partial/offset/nonincrement/overflow
rather than adopting model-specific clipping or ignored hardware writes.
Raw instruction bit patterns are preserved exactly, not validated as executable
shader ISA. No GPU dispatch. Program state, raster state, REF/NOP statistics,
and consumer GET commit only on a fully admitted state-only batch. On failure,
staged transform and raster counters report validated prefix but no commit.

Tests:
* make test-transform-state: compact generated guest 165 retired exit0,
  8 transform packets/25 words, 5 uploaded instructions, one overwrite,
  terminal slot543, explicit load/start updates and untouched absent slots,
  mixed raster and REF batch. Old profile stops on load method.
* 11 negative scenarios: draw, flip, invalid load/start, overflow, partial,
  >32 words, nonincrement, truncated, mixed-range, missing load; all fail
  transactionally, preserving prior microcode/all absent slots, cursor,
  raster state and REF/GET. Independent C++ checks 6679 assertions/12 cases.
* make test-public-transform-state PRIMITIVES_ELF=/path/to/primitives.ppu.elf
  on separately validated newer FPU PPU core; no CPU delta in this patch.
  Pinned original guest still writes PUT1554, GET1000, retirement 18574,
  zero accepted batches/frame. The 0.33 first rejection at method 1e9c
  is now staged along with exact original 20-word VP payload (5 instructions).
  Next precise rejection is method 1ff0 vertex attribute input mask,
  header00041ff0 payload9 IO10e8; raster staged9/25, transform staged2/22,
  all committed0. External ELF and binary captures not bundled.
