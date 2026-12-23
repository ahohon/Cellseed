# Bounded fragment FRC reference from actual static4 (isolated 0.74)

Independent reference-pipeline addition, no live FIFO execution,
surface/tiling/compression changes, GPU game or whole-original-shader claim.
FRC is a reusable fragment arithmetic operation used by public static4
and other pinned static shader programs. The primary NV_fragment_program
[section 3.11.5.10](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
defines the component-wise fractional part using floor subtraction,
including negative inputs and positive-zero result for signed zero.
The PS3 encoding witness follows pinned [PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56); only
canonical unconditional full-float R0.mask, R0.swizzle is supported.
RSX halfword-swapped instruction encoding is preserved. No abs, negate,
saturate, scale, condition flags, flow or H-precision admitted.

Exact bounded numeric domain: every *read* component finite binary32
signed dyadic 1/256 grid in [-2,2], including signed zero; the integer
remainder with positive divisor 256 yields exact mathematical frac.
Only active destination lanes change; source swizzle snapshot before
overlapping masked destination write, inactive lanes remain untouched.
Undefined or non-grid inputs are explicit errors before state/output.
This avoids guessed approximations, exceptional floating-point behavior
or physical PS3 rounding claims. Fragment reference accepts two
instructions: a supported existing COL0/TEX0 MOV (possibly partial)
followed by terminal FRC; liveness proves each source read and final
output lane, and TEX0 coordinate-control check remains strict.
GLSL translator emits the same swizzled/masked fract statement for
both fragment and independent raw Vulkan probes.

External witness: original public RPCS3/ps3autotests commit
b5cff063354cbfaa8027621f39561e4a2a1543dc,
[static4 Cg source](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.cg) uses fractional hash/noise arithmetic (no particular source-line mapping inferred); actual [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf) SHA256 cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7,
FPO container file offset0x20524 SHA
e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd,
ucode starts container+0x160, length0x6330 SHA
3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee.
A structural walk (not semantic execution of other instructions)
finds 1150 instructions and437 embedded literal slots, exact terminal
boundary. Actual FRC at ucode+0x48b0, zero-based instruction842,
321 prior literal slots, SHA256
a8d49880a45b06a71ad6e951de1b1b3cf641f295e864763d59499228c6c39330:
canonically full-float R0.x = FRC(R0), nonterminal.
It is decoded untouched, then only its END bit is isolated for the
separate owned MOV and GPU probes. Source ELF never modified or bundled.
No other static4 instruction is inferred as supported by this test.

Validation: 3840 exhaustive masks/swizzles,16384 signed vectors,
117 invalid singleton mutations, undefined/non-grid/range/NaN/inf
rejection, partial-write/overlap/coordinate/liveness/truncation controls.
Six Vulkan fragment scenes96/96 exact RGBA8 including signed authored
producer with original isolated instruction; actual original VP is not
claimed. Independent Vulkan compute uses the production FRC statement
on algorithmically generated signed-grid data (not CPU-uploaded result),
comparing raw IEEE words to independent rational floor subtraction.
All 1025 possible values per lane plus signed-zero case, five masks/
swizzles incl original, 20520 raw binary32 words exact. CPU device
llvmpipe LLVM19.1.7. Existing fragment routes remain unchanged.

Normal CPU: make -C fp-mov-reference test-frc.
Optional original witness: STATIC4_ELF=/path/to/pinned/static4.elf.
Vulkan: make -C fp-mov-reference test-frc-vulkan GLSLANG=... SPIRV_VAL=...
with suitable CPU Vulkan ICD. The raw Vulkan compute test is deliberately
independent of texture sampling and UNORM quantization.
