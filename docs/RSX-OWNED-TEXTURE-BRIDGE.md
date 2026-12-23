# Owned guest strict-interior textured TRIANGLES

A separate explicit host opt-in enable_owned_texture_bridge(renderer)
extends the owned triangle transaction with actual guest texture state,
texture bytes, vertex UV source and a supported guest fragment TEX
instruction. The default CLI, original public primitives profiles,
untextured owned TRIANGLES and compressed static1 depth refusal are
unchanged.

## Bounded admission and primary evidence

The previously validated texture-reference and fp-mov-reference
canonical local A8R8G8B8 unit-zero state sequence is used unchanged
except for an independently backed local texture offset:

- OFFSET/FORMAT 0x1a00: local offset and 0x0001a529 (linear normalized,
  2D, one level); 0x1a10 identity channel remap 0xaae4.
- 0x1a18 2x2; 0x1840 depth one/pitch 12; 0x1a0c enable 0x80000000.
- 0x1a14 nearest filter 0x01012000 and 0x1a08 clamp-edge 0x00030303.
- 0x0b40 TEX0 coordinate control 1.

See [PSL1GHT LoadTexture/TextureControl/TextureFilter/TextureWrapMode](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librsx/commands_impl.h),
[PSL1GHT register definitions](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/rsx/nv40.h),
and [PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/rsx/rsx_fp_ucode.h).
These are the methods and checked instruction encoding previously
covered by texture-reference and fp-mov-reference/test_tex.py.
The vertex programs use the existing author-owned identity VP
instructions from vp-mov-reference/identity.hex (input ATTR0 position,
ATTR1 F32x2 UV, output POSITION and TEX0, output mask 0x4001).
The existing interpreter evaluates the actual uploaded instructions.
The fragment code must match the previously validated full-write,
terminal unit-zero TEX R0.xyzw from TEX0.xyxy exactly. No arbitrary
shader translation, new opcode guessing or copied external code.

The texture sequence is fully validated in every publication; no
unsupported texture-state carryover. A 20-byte immutable snapshot
contains two 8-byte rows with 4 bytes of inter-row padding. No overlapping
color/depth attachment, no unsupported format, mip/aniso, swizzle,
compressed/tiled layout, or missing/changed coord control. The prior
source and draw transaction provides immutable vertex/texture/shader
copies and stages all active color/depth rows privately.

Exact integer screen vertices, W=1, window Z=0, Q8 normalized UV, and
strict interior sample centers permit rational interpolation. Nearest
selection compares the rational numerator to 1/2 without rounding;
exact internal texel ties and edge ties are refused. The sampler
reads big-endian A,R,G,B directly from that private snapshot. This is
a bounded analytical host model, not physical PS3 calibration.

## Actual owned input and backing

The ELF performs PPU load/store copies of authored FP, vertex data,
texture bytes and command packets, writes PUT with its own STW at
0x18138 (instruction 0x92560000), then observes committed GET and exits.
The observer independently evaluates the axis-aligned triangle UV
half-planes directly from the authored right-triangle coordinates,
compares all 4096 active ARGB words and 4096 Z/S words and every
inter-row padding byte. The two triangles exercise all four independent
texel colors: 546, 352, 341, 369 visible samples (1608 lit), 2488 clear
and five overlapping equal-depth samples retaining the earlier draw.
A genuine complete transaction commits two draws, GET=PUT=0x1254,
REF=0x11223344. Guest retired 1040, two imports, exit zero.

The guest color attachment readback has SHA-256
4f6e10b4aa48cb31a5477372d8152285ae1ba9292f37b3806a389e85ebad97db
(16384 active BE ARGB bytes); 149 live FIFO words, 596 BE bytes, SHA-256
129bdcd38a8f5162cf66be2cb91c98f190fd3d2cc70ca0e2569b7561d4dee687.
The native PNG is a channel conversion of actual committed guest
backing. The 8x preview is nearest-neighbor enlargement only.

Run make test-owned-texture-bridge. Legacy refusal and mutations of
format, coord control, attachment alias, FP opcode, exact internal
texture tie, second scope UV, and late unknown packet leave guest
attachments and GET/REF unchanged. No game, public application,
flip, physical coverage/fidelity or FPS is claimed.
