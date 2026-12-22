# Explicit fragment program binding state (delta 0.38)

Opt-in `--lv2-cell-page-gcm-fragment-binding` extends the bounded 0.37
vertex array metadata. No microcode fetch/decode/execute, shader execution,
surface clear, draw, synchronization, flip, IRQ, present or rendered frame.
Previous profiles unchanged.

Public ABI:
* [PSL1GHT commands_impl.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/librsx/commands_impl.h),
  LoadFragmentProgramLocation writes FP_ADDRESS `(location+1)|(offset &
  0x1fffffff)` and separately, FP_CONTROL raw program control word.
* [PSL1GHT gcm_sys.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/gcm_sys.h):
  local location0, main location1. [RPCS3 method enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h):
  SET_SHADER_PROGRAM 0x8e4 and SET_SHADER_CONTROL 0x1d60, 32-bit export
  flag and temp-register control field. [RPCS3 decoder](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_decode.h):
  raw address and raw shader control words.

Bounded optional descriptor admits only one-word incrementing FP_ADDRESS
with low byte exactly1 (local encoded location and conservative 256-byte
alignment, same as the existing independent Cellseed FP replay profile),
no bits above 0x1fffffff, and a complete readable first 16-byte instruction
within allocated actual local VRAM. This does **not** inspect instruction
bytes, search for LAST, infer program length, or validate shader ISA. Address
0 is valid if encoded 1 and backed. One-word FP_CONTROL admitted only
after known address and exact 0x02000440 (full-precision two-temp control
declaration used in existing reference and original ELF). State records
raw address, extracted offset and control, no effects or execution. No
other control mode or main-memory fragment address admitted. All state
staged with earlier vector/VP/parameter/raster registers and REF/NOP/GET;
unsupported packet rejects entire transaction unchanged.

Targeted test generates a real compact guest, binds/rebinds addresses
0x100 and 0xf8fff00 (last aligned block), writes exact raw control, actual
state-only PUT/GET. Twelve negative cases (draw/flip, location, main
memory, alignment, high bits, out of range, unknown control, multiword
packet, nonincrement/truncation, control-before-address); independent
observer verifies prior binding, vertex/parameter/VP/raster/GET/REF
unchanged. Previous profile stops at FP_ADDRESS.
Optional public proof `make test-public-fragment-binding PRIMITIVES_ELF=/path/to/primitives.ppu.elf`
verifies pinned original still #18574 at actual guest PUT write. 0.37
rejection 0x8e4 now staged: local raw packet 0xa8c001 ->0xa8c000, exact
FP_CONTROL 0x02000440, two complete packets; next unsupported DMA context
method 0x194 header0x00040194 value0xfeed0000 IO1178. PUT1554 GET1000,
zero accepted batches or frames. External ELF and binary captures not bundled.
