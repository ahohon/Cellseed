# Natural fifth MAD: explicit agreement-only experimental prefix (0.83)

The strict natural-start 0.81 profile still stops before original SIN
after three exact rows. The 0.82 analytic host SIN experiment still
stops after four modeled instructions, with exact prefix three and
sticky UNCALIBRATED_ANALYTIC_SIN. This separate opt-in observer admits
the fifth actual MAD **only when independent IEEE binary32 fused and
separate-rounding mathematical models agree bit-for-bit on both
active lanes**. Divergent inputs refuse; no physical PS3 rounding
selection or exact PS3 result is inferred. The earlier uncalibrated
SIN taint is always preserved. No live RSX backend, full original
shader/game, image or FPS claim.

## Actual fifth and unsupported sixth boundary

Same public original [static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7,
first 144-byte authentic prefix pinned identically to 0.82. Actual
fifth +0x70 MAD R1.xy=R0.xy*constant.xy+constant.z with source row SHA
3ec448bae9e2ba0acf3dff1fa42b82b3a24533cfb3fff2e6346fae1cf7cfd4f8;
+0x80 raw literal SHA
2838d1b9dd7c2f30613ff64d000747e3f1d46922bbac70d833cfd8e7e7be1aa2,
words {0x3ab60b61,0x3b088889,0xbf000000,0x00000000}
(two actual rounded reciprocal scale coefficients and -0.5). These are
not silently replaced with exact reciprocal rational numbers.
Actual preceding R0.xy=(720*u,480*v) is restricted to the verified
TEX0.xy exact Q8 [0,1] inputs and actual scales720,480. For admitted
pairs the fifth row writes only R1.xy, mask3. R0.x/y exact prior
coordinates and tainted analytic R0.z preserved, R0.w/R1.zw/R2/R3
undefined. Verified prefix stays3, modeled retired5 on admission.
Step5 quality records IEEE_BINARY32_MAD_AGREEMENT while sticky
UNCALIBRATED_ANALYTIC_SIN remains.

Actual sixth +0x90 MUL row SHA
7c9da8e01f0b01d253348284aef85bdf2cfbf5963acac7155302063553a9607b,
literal +0xa0 SHA
58987b88697a4ed1257ad74cdf58dfe2a1a886f29788ef04ea303bb10363548d,
raw constants {0x3d4ccccd,0x3c23d70a,0,0}. This next actual row
consumes uncalibrated SIN and non-Q8 constants and is explicitly
unsupported. No fake advancement. Original first176-byte SHA
a66a5dc12557868e87b28af15a4cc5421dcdccaa63141d831740af64c40609e0;
all original instruction and literal words remain unchanged, END
included. No external original binaries/images bundled.

## Arithmetic and explicit refusal

Primary NVIDIA [NV_fragment_program §3.11.5.15](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents component-wise MAD multiply and add. This does not establish
PS3 physical fusion/rounding behavior for these coefficients.
Production CPU calculates both candidate full binary32 outcomes with
integer ratio nearest-even rounding: fused exact product-plus-add
then round, separately rounded binary32 product then sum and round.
Independent tests select candidate rounded binary32 words and
certify exact rational values against adjacent-float midpoint cells
with tie-even check, including explicit halfway controls.

Exhaustive 257 values per lane: x80 agree/177 diverge; y100 agree/
157 diverge. Thus 8,000/66,049 actual TEX0 pairs admitted, 58,049
explicit divergence refusals before advancing. At midpoint u=v=.5,
fused mathematical words 0x32500000 and 0x32e00000, separate models
both +0. No selected rounding model on divergence. Prior states
remain immutable; strict and earlier experimental profiles are
independently preserved. Actual next-boundary/literal 256 single-bit
mutations, all176 truncations, coordinate-domain and altered-scale
controls refuse.

## Separate host GPU probes, including preserved discrepancies

Independent raw arithmetic probe is NOT admitted prefix execution
for divergent inputs. Over 1,026 operand pairs, separately emitted
SPIR-V GLSL.std.450 Fma and precise FMul/FAdd with NoContraction
result IDs were validated and read back. On this software Vulkan
llvmpipe device, **the explicit Fma request did not yield fused
mathematical rounding on divergent inputs**: 719/2,052 lane words
matched both (agreement), 1,333 matched separate only, zero fused-only
or outside both. Precise separate matched its mathematical model
2,052/2,052. The initial expected-fused-equality failure and detailed
measured differences are retained in logs. No assumption of exact
physical PS3 behavior or claim that the divergent prefix is accepted.

An additional initial unqualified natural-prefix GLSL probe even
changed an admitted output at u=2/256, v=230/256, y raw 0x3ecc0000
vs agreement word 0x3ecc0002. This was an observed host translation/
optimization discrepancy (exact compiler cause not assumed). The
final diagnostic explicitly preserves preceding coordinate MUL as a
precise intermediate and the fifth result with precision qualifiers;
SPIR-V checks require NoContraction MUL boundary across every mode
and appropriate additional arithmetic decorations or explicit Fma.
This avoids collapsing the actual two arithmetic rows into an
unverified reciprocal-scale shortcut. Failure logs retained.

Final admitted-only actual fifth probe preflights every pair
through CPU agreement checks, then tests 1,026 admitted pairs in
three separate host diagnostic modes (production precise expression,
explicit Fma, precise separate). 6,156/6,156 exact new R1.xy words
and 6,156/6,156 exact inherited R0.xy words. Prior analytic SIN:
3,078 separate diagnostics with mathematical error bound
9.07680682e-9, not PS3 precision. 33,858 separate undefined marker
words unchanged, 2,052/2,052 independently uploaded input words
exact. These markers are not guest register values. No CPU results
uploaded. Divergent probe behavior does not alter admitted subset,
verified prefix or sticky taint.

CPU: make -C fp-mov-reference test-agreement-mad-prefix.
Vulkan: make -C fp-mov-reference test-agreement-mad-prefix-vulkan
GLSLANG=... SPIRV_VAL=... with supporting Vulkan CPU ICD.
Add STATIC4_ELF=/path/to/pinned/static4.elf for authentic witness.
Old strict prefix and experimental SIN remain separate.
