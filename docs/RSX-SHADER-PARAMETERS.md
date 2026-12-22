# Explicit shader parameter state (delta 0.36)

Opt-in `--lv2-cell-page-gcm-shader-parameters` extends the bounded 0.35
transform state. Old profiles unchanged. No shader execution, timing,
surface clear, draw, synchronization, flip, IRQ, present or rendered frame.

Public reference:
* [PSL1GHT commands_impl.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/librsx/commands_impl.h):
  LoadVertexProgramBlock sets input/output masks and timeout register to
  one of 0x0020ffff or 0x0030ffff; LoadVertexProgramParameterBlock writes
  constant load index plus up to 32 words in complete vec4 groups.
* [RPCS3 method enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h):
  input mask 0x1ff0, output mask 0x1ff4 with 22 documented output flags,
  timeout 0x1ef8, constant load 0x1efc, data base 0x1f00.
* [RPCS3 RSX decoder](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_decode.h):
  16 named input slots, output flags. [NV4097 header](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/NV47/HW/nv4097.h)
  specifies 468 writable constants; [NV4097 implementation](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/NV47/HW/nv4097.cpp)
  computes constant addresses load*4+method delta; unlike program upload,
  constant data does not advance load.

Narrow state admits 16-bit input mask, documented 22-bit output mask,
two exact requested timeout words (no actual timing), explicit constant
load 0..467 plus complete vec4 raw payload, max32 data words; combined
load + data or separate base data packet, no implicit cursor advance or
guessed reset state. Reject overflow/partial/reserved/nonincrement packet
and missing load without truncation. Preserve all raw BE words as bit
patterns (including NaN; data storage only). State-only transaction stages
raster, transform, shader parameters, SET_REF/NOP and GET; any unsupported
packet rejects entire batch. No accepted draw or flip.

Targeted test generates a real compact ELF with actual FIFO PUT and state
readback, 7 parameter packets/21 words, four vec4 writes (one overwrite,
last slot467), prior raster+raw VP state and REF. Eleven invalid batches
plus missing load explicitly stop without changing prior state; independent
C++ observer checks every constant slot including untouched slots, prior
raster/VP/GET/REF. Previous profile stops at input mask.
Public optional `make test-public-shader-parameters PRIMITIVES_ELF=/path/to/primitives.ppu.elf`
verifies pinned original unchanged (published 0.35 PPU core). Old profile
rejects input mask at IO10e8; new profile validates three packets/19 words
including load256 and four constants, next reject 0x1740 vertex array
format, header0x00041740 payload0x1032 IO1140. Original #18574, guest
PUT1554 GET1000, zero accepted batches/rendering/frame. External ELF and
binary captures not bundled.
