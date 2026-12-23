# Explicit uncalibrated analytic SIN experiment (isolated 0.82)

The 0.81 natural-start observer remains unchanged, with 3 exact
instructions and explicit refusal before original SIN. This separate,
explicitly selected diagnostic admits one extra analytic host-model
instruction. It is not physical PS3 SIN calibration, a live renderer,
whole shader, game or FPS result. A sticky
UNCALIBRATED_ANALYTIC_SIN label begins at the fourth step; verified
exact prefix stays three, even when a host analytic result rounds
exactly. Other registers and undefined lanes remain untouched.

## Primary semantics and calibration boundary

NVIDIA's [NV_fragment_program §3.11.5.32](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents scalar sine approximation in radians, replicated to
result components. Its absolute-error guarantee only covers
angles in [0,2*pi); outside that interval the approximation error
can increase. The actual static4 natural prefix's argument is 31
radians, outside that range. The NVIDIA guarantee is not a measured
PS3 result. The public measured RSX
[fragment_tests/results.txt](https://github.com/kd-11/rsx-testing-shenanigans/blob/9a507b20b73975ae1fb0d35353c30e04b7a5c22e/fragment_tests/results.txt)
at pinned commit records raw results for NRM/RCP/RSQ/EX2/LG2/DIV/
DIVSQ/MUL, not a calibrated sine value at 31. Pinned
[PSL1GHT microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
identify SIN opcode0x23. No physically justified approximation
rule or exact PS3 result is inferred.

Explicit host-model domain is integer radians 0..32 only, +0
included; negative, fractional, nonfinite, out-of-range and -0
refuse. CPU uses mathematical host sine rounded to binary32,
not a hardware emulation guarantee. Vulkan uses diagnostic GLSL
sin on the same limited inputs. GPU probes are compared separately
to an independent mathematical oracle, with an explicit **host
diagnostic** absolute error tolerance 2^-20, not the NVIDIA
in-range bound or a physical RSX guarantee.

## Actual natural window and next unsupported boundary

Same original public static4 [ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7,
FPO/ucode and first 112 bytes pinned identically to 0.81.
Original +0x60 SIN R0.z from R0.z (31 radians), SHA
94b5f200798e07f8db4b4ae143dd0facabdec0de9aa0ab7c82d2477af5a1657b.
Strict mode still stops before it. Experimental mode computes
host analytic R0.z, preserves already exact x/y, leaves w and other
registers undefined. Exact prefix count three, model count four;
sticky model taint not cleared even if mathematical zero is exact.
It stops before genuine next +0x70 MAD, SHA
3ec448bae9e2ba0acf3dff1fa42b82b3a24533cfb3fff2e6346fae1cf7cfd4f8,
and its actual +0x80 literal SHA
2838d1b9dd7c2f30613ff64d000747e3f1d46922bbac70d833cfd8e7e7be1aa2.
The literal contains two non-Q8 reciprocal scale coefficients;
no broader MAD or fake execution admitted. The first 144 source
bytes have SHA
8404ee09f0ede380f3067def7182bf40197c50478b4b8c9feb42aae21f976c30.
Original instruction and literal bytes, including END, unchanged.
External ELF/image not bundled.

## Independent mathematical oracle and measured host diagnostics

Exact rational Taylor series for every integer n in [0,32], no
host sine or floating-point range reduction in the oracle.
Use 128 terms; subsequent terms alternate and their magnitudes
decrease (bounded ratio ≤1024/(256*257)). Exact partial sum and
partial sum + next term bracket mathematical sin(n), width <2^-100.
The entire resulting rational interval is checked inside the
candidate binary32 rounding cell between its adjacent-float
midpoints, rather than assuming a double-rounded result.

CPU 33/33 correctly rounded mathematical binary32 results
against certified intervals. Maximum mathematical absolute error
bound 2.953683498e-8, actual31 raw 0xbecede06
(-0.4040376543998718), bound 9.07680682e-9. All 66,049 actual
TEX0.xy pairs preserve the strict first3 snapshots/domain/liveness;
256 next-boundary mutations, all 144 truncation lengths, angle
domain refusals and sticky taint including exact zero pass.

Independent dynamic Vulkan input: 1,026 integer-angle probe
results. 871 equal certified binary32 rounding, 155 differ by no
more than one ULP; observed mathematical absolute-error bound
4.088586029e-8. At dynamic actual angle31 raw 0xbecede06, bound
9.07680682e-9. Input roundtrip 1,026/1,026 exact and 3,078 separate
undefined marker words preserved.

Vulkan actual fourth natural step over 1,026 independent TEX0.xy
pairs: all 1,026 analytic sine words equal certified mathematical
binary32 rounding, raw 0xbecede06, mathematical error bound
9.07680682e-9, no detected rounding mismatch in this analytic case.
2,052 inherited coordinate words exact, 2,052 independent
input-identity words exact, 13,338 separate undefined diagnostic
markers unchanged (not guest data). Output never reads undefined
register lanes. No CPU result upload. The constant natural-angle
case and dynamic-input angle probes are measured separately; no
claims about physical PS3 sine accuracy.

CPU: make -C fp-mov-reference test-experimental-sin-prefix.
Vulkan: make -C fp-mov-reference test-experimental-sin-prefix-vulkan
GLSLANG=... SPIRV_VAL=... with supporting Vulkan CPU ICD.
Add STATIC4_ELF=/path/to/pinned/static4.elf for authentic witness.
Old strict prefix and all earlier tests are separate.
