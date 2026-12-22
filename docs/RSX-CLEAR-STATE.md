# Explicit transactional local clears (delta 0.40)

Opt-in `--lv2-cell-page-gcm-clear-state` extends bounded 0.39 surface state
with **real guest VRAM memory effects** for a successfully accepted clear-only
batch. Previous profiles unchanged. No draw/shader execution, sync, flip,
IRQ, host renderer, present or frame.

Public ABI:
* [PSL1GHT commands_impl.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/librsx/commands_impl.h):
  SetClearColor/SetClearDepthStencil write raw values; ClearSurface writes
  CLEAR_BUFFERS mask followed by NV4097 NO_OPERATION with zero payload.
* [RPCS3 method enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h):
  CLEAR_SURFACE 0x1d94, COLOR_CLEAR_VALUE 0x1d90, ZSTENCIL_CLEAR_VALUE
  0x1d8c, mask depth1/stencil2/R0x10/G0x20/B0x40/A0x80. [Decoder](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_decode.h)
  specifies ARGB bytes and Z24 upper24/stencil low8.
* [RPCS3 methods reset state](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_methods.cpp):
  ZSTENCIL_CLEAR_VALUE=0xffffff00, default scissor width/height4096 origin0,
  color mask all enabled, depth mask1, stencil maskff. We explicitly use
  these model reference reset values in this opt-in only, not a physical
  console measurement. [RPCS3 Vulkan clear](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/VK/VKGSRender.cpp)
  clips scissor to actual framebuffer and clears selected aspects; [GL
  clear](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/GL/GLGSRender.cpp)
  applies stencil write mask.

Bounded mode requires complete validated local linear A8R8G8B8 + Z24S8
surface from 0.39. Clear mask nonempty subset of 0xf3, full color-write
mask (explicit or reference reset) for color clears and depth mask1 for
depth clear. Clear color must be explicit, Z/stencil defaults from above
or explicit raw value. Accept ordinary single-word ZSTENCIL_CLEAR_VALUE,
stencil mask0..255, depth mask0/1, bounded scissor and exact zero-payload
NO_OPERATION. Scissor intersected with surface clip origin0/actual dimensions;
fully outside regions explicitly stop. No other clear-rectangle semantics.
Validate complete guest read/write ranges, preserve unselected ARGB
channels; for Z24S8 preserve stencil on depth-only, apply stencil write
mask to low8 only; preserve depth on stencil-only. No padding writes.
Each clear creates an immutable plan (max16 and <=32 Mi pixel-aspect
operations per transaction). Plan holds exact bases, pitches, dimensions,
masks and values; no pixels read/written while parsing. All plans replay
in stream order only after all FIFO packets validate, then commit GET,
REF and register state. No host allocation or mapping changes during
commit; ranges were prevalidated against live local backing. Unsupported
later method rejects entire batch and leaves local bytes, GET, REF and
all earlier state unchanged. No claim of complete hardware clear semantics.

Targeted test uses actual guest-written 4×4 color/Z buffers with 64-byte
pitch and padding sentinels. Accepted transaction: full mask0xf1 and two
scissored partial color/stencil/depth clears, overlap order, default and
explicit Z/stencil values, checks every color/depth pixel and untouched
padding. 310 retired instructions, exit0, color20 and depth24 pixel-aspect
writes, no draw. Twelve invalid/rejected scenarios include full first
batch rollback, previous committed clears retained after unsupported
draw/flip, invalid masks, disabled color/depth masks, out-of-bounds scissor,
17th planned clear, malformed packet, missing color or surface. Independent
observer verifies prior state and exact all-pixel rollback, 969 checks/13 cases.
Previous profile stops at clear.

Public `make test-public-clear-rollback PRIMITIVES_ELF=/path/to/primitives.ppu.elf`
verifies pinned original unchanged. Original #18574 stages one full
1280×720 color and depth clear (921600 pixels each), reference default Z
and explicit clear color; SDK trailing NO_OPERATION is admitted, next
unsupported point-size method0x1ee0 payload0x40a00000 IO0x1208.
Actual PUT1554 GET1000, zero accepted batches/clears. Read-only observer
captures every word of both active areas before original PUT and compares
after failure: exactly 1,843,200 words / 7,372,800 bytes unchanged, no frame.
External ELF and captures not bundled.
