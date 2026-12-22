# Explicit vertex array binding state (delta 0.37)

Opt-in `--lv2-cell-page-gcm-vertex-arrays` extends the bounded 0.36
parameter state. No vertex fetching, shader execution, surface clear, draw,
synchronization, flip, IRQ, present or rendered frame. Previous profiles
unchanged.

Public ABI:
* [PSL1GHT commands_impl.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/librsx/commands_impl.h),
  BindVertexArrayAttrib writes format `frequency<<16 | stride<<8 |
  elems<<4 | dtype` and address `location<<31 | offset`.
* [PSL1GHT gcm_sys.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/gcm_sys.h):
  F32 type2, U8 type4, local location0, main location1, sixteen attrs.
* [RPCS3 method enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h):
  OFFSET base0x1680, FORMAT base0x1740, F32 type2, U8 normalized type4;
  [RPCS3 decoder](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_decode.h)
  confirms bit fields and 16 contiguous array registers.

Bounded optional descriptor state admits F32 with 1..4 components, packed
normalized U8x4, frequency0 only, nonzero stride at least element width
and aligned to component bytes. Only 16 contiguous indices and positive
ordinary incrementing packet counts inside the appropriate register range.
Only local location0 with matching prior format, aligned offset, complete
first element in actual allocated local VRAM with readable backing.
On reformat with existing offset revalidate it before commit. No assumed
draw vertex count or suballocation ownership: capacity is the maximum
number of complete stride-spaced elements fitting in the **remaining
backed VRAM**, not a claim of guest buffer length or authorized draw range.
Format-only descriptor remains unbound with zero capacity. Main-memory
location, zero stride, other sizes/types/frequencies, incomplete backing,
nonincrement and out-of-range groups explicitly stop. No attribute bytes
are read, just address/range validation. Vertex state is staged with all
earlier raster/VP/parameters, SET_REF/NOP/GET; unsupported packet rejects
entire transaction preserving committed state.

Targeted test generates real guest FIFO, binds attrs0,3 and 15 at last
complete word, attr1 format-only; six packets/seven writes, actual
nonzero GET on state-only batch. Fourteen invalid cases (unsupported
draw/flip, type/count/stride/alignment/frequency, index span, location1,
out-of-bounds offset, unsafe reformat, nonincrement/truncation, missing
format) and independent C++ observer verify no partial changes to prior
bindings, raster/VP/parameter state or REF/GET.
Public optional `make test-public-vertex-arrays PRIMITIVES_ELF=/path/to/primitives.ppu.elf`
verifies pinned original still #18574 at actual guest PUT write. 0.36
rejection 0x1740 now staged: attr0 format0x1032/local0xa8c400 and attr3
format0x1044/local0xa8c40c, four packets/four words; next rejection
fragment program address 0x8e4 header0x000408e4 payload0xa8c001 IO1160.
PUT1554 GET1000, zero accepted batches/vertices fetched/frame.
External ELF and binary captures not bundled.
