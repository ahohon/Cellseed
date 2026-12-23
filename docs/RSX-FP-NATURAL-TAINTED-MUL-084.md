# Natural sixth MUL: bounded analytic-model propagation (0.84)

A separate opt-in CPU observer extends the 0.83 fifth-MAD
agreement-only profile by one actual row, not the strict exact
prefix. The earlier observer APIs and boundaries are unchanged.

The independent public [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
was downloaded again from the pinned commit after workspace reset,
SHA-256 cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7.
The prior full fragment object and 1,150-instruction/437-literal
stream verification was rerun from that ELF. No external binaries
or images are included in this update.

Actual sixth +0x90 full-register MUL row words
{02001802,1c9d5400,00008002,0001c800}, with literal at +0xa0
{3d4ccccd,3c23d70a,00000000,00000000}, are unchanged.
Write mask z,w (12), destination R1, source0 R0 swizzle zzzz,
source1 literal swizzle xxxy (active lanes x,y). Only R0.z is
read. The previous R1.xy agreement words remain intact, R0.xyz
remain intact; R0.w and R2/R3 stay undefined. No read of an
undefined lane occurs. The next actual +0xb0 MUL uses half-register
destination encoding and is refused, with literal +0xc0 also pinned.
The first 208 bytes have SHA-256
b1d5210f354981908a7b908c7611ec0d228c64816824874e504943d4fb38fbe0.
No END or source words changed.

The mathematical model admits only the exact original first176 bytes,
the certified host binary32 sin(31) word 0xbecede06 and the actual
literal coefficients. Exact dyadic products are formed using integer
rational arithmetic and rounded to nearest binary32 ties-to-even.
The independent test uses a host candidate certified against the
adjacent representable midpoint cells, not the implementation's
integer rounding function. Independent Taylor interval arithmetic
also proves the model's source word. Result R1.z/w words:
0xbca57e6b/0xbb846522. Mathematical absolute error bounds relative
to real-valued mathematical sine times the exact binary32 literal:
2.19720192907e-10 / 7.9692801471e-11. These are **not** physical PS3
errors or a calibration of its SIN or arithmetic.

All 66,049 Q8 texture-coordinate pairs checked; 8,000 admit exactly
the previous agreement subset, 58,049 refuse at the fifth actual MAD.
16,000 newly modeled R1.z/w words, inherited R1.xy words verified
against independent agreement models; all state and liveness before
the sixth row retained. 1,664 single-bit mutations and 208 truncations
refused; unsupported source and coefficient controls refused.
Modeled retired6, verified_prefix3, sticky UNCALIBRATED_ANALYTIC_SIN
unchanged. Step quality explicitly labels IEEE_BINARY32_MUL_OF_ANALYTIC_MODEL.

Run `make -C fp-mov-reference test-tainted-mul-prefix` for the
owned fixture, or additionally pass `STATIC4_ELF=/path/to/pinned.elf`
for the actual original. No Vulkan execution claimed in this update:
the recovered environment lacks Vulkan headers, ICD and shader
compiler/validator. No live RSX backend, full original shader, image,
game or FPS assertion.
