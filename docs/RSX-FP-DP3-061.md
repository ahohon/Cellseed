# Exact-grid bounded fragment DP3 reference (0.61)

This independently extends the existing offscreen fragment decoder with
opcode 5, DP3 (three-component dot product). It does not execute the full
external shader, texture arithmetic DP3, live GCM, or gameplay. The primary
[PSL1GHT fragment microcode definitions](https://github.com/ps3dev/PSL1GHT/blob/fa567eca3c96464c29aecdf19424994776d5c419/common/librsxcgc/common/rsx_fp_ucode.h#L5-L56)
describe raw instruction bits, source types and the DP3 opcode. The corresponding
[ARB fragment program §3.11.5.5](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_fragment_program.txt)
and [NV fragment program §3.11.5.5](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
specify three-component dot and scalar replication; these explain the
NV-family operation, not a physical RSX precision guarantee. The pinned
public [rsx_fp_static_test4 Cg source](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.cg)
contains several dot expressions; no particular source line is asserted to
map to the instruction below. Its actual unmodified public ELF
[rsx_fp_static_test4.ppu.elf](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
has symbols for the fragment container, not merely a synthetic Cg imitation.

## Actual opcode evidence

ELF SHA-256 `cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7`.
The actual `.data` section has VA 0x30520, file offset 0x20520;
symbols `_binary_fp_shader_fpo_start`=0x30524 / end=0x369b4.
Container 0x6490 bytes at file offset 0x20524, SHA
`e9b2492496980ec8b1d4d590951a15215d71fcff19f1fb0339266be5b07811fd`.
Header (eight BE words): 0x1b5c,6,0x6490,4,0x20,0x140,0x6330,0x160.
Microcode span in container offset 0x160, length 0x6330;
SHA `3bc98fe5363128434607798f261d33641964c3e547a9234ac807b1b5106fc6ee`.
At microcode offset 0x150, the real two-halfword-swapped instruction has
SHA `acce10ce048acc595066a5bf3f95e8205d9b7914f32f8c4fed21b84ae20a36cf`.
It decodes to unconditional full-float DP3, R0.x mask, identity swizzle
on both R0 sources, nonterminal. The optional `public_dp3.py` extracts and
validates that exact instruction from the unmodified ELF, executes
its independent bounded CPU operation, then changes **only LAST** for the
isolated generated GLSL/Vulkan case using our own initial MOV and VP/geometry.
Neither the ELF, shader container nor external source is distributed here.
The public shader as a whole remains far outside this decoder's profile
(many other opcodes, registers, conditions and half precision).

## Exact scope and precision

Accept one canonical initial input COL0/TEX0 MOV (possibly partial)
followed by exactly one terminal DP3, full-float direct R0 sources and
destination, arbitrary four-lane encoded source swizzles and nonempty
destination mask. DP3 uses the first three swizzle positions of each
operand and broadcasts the scalar to the enabled destination lanes,
leaving others unchanged. Every actual read lane must be defined, and
every output lane must be defined after MOV+DP3; ignored fourth swizzle
positions need not be. The direct TEX0 path honors the existing coordinate-control check only
  on initial defined lanes. No saturation, scale, special modifiers, constants,
non-R0 registers, flow, texture route, or other PREC accepted.

All actual arithmetic-read lanes must be finite exact multiples of 1/256
in [-2,2]. CPU forms the exact integer products and sum divided by 65536.
Maximum absolute numerator is 3*512^2 < 2^20, so all products and sums,
irrespective of reduction order or FMA contraction, are exactly
representable in binary32. The GPU emits the independent GLSL
`dot(vec3,vec3)` expression and writes only the selected destination lanes.
No claim is made about RSX rounding, exceptional values, cancellation
outside this exact domain, half/fixed precision, or general DP3 semantics.
Non-grid/invalid lanes fail before host fragment compilation in the
bounded replay. Immutable instruction/program data and a new output tuple
mean invalid evaluation cannot partially modify the caller's register data.

## Verification

- Five 4x4 actual GLSL/Vulkan graphics draws: partial-x original-shaped
  dot with preserved components, full-mask independently swizzled dot, partial input
  where uninitialized fourth reads are irrelevant, and partial write
  completing an otherwise partial input, and direct TEX0 varying (not a
  texture fetch). 80/80 literal expected RGBA8.
- 65,536 independent swizzle pairs, 45 mask cases, 16,384 deterministic
  signed grid samples, domain edge values and undefined-source guards.
- Every 128 raw-bit mutation of canonical partial-x DP3: 19 allowed field
  edits, 109 rejected; incomplete instructions, wrong LAST, incomplete
  output, non-grid/non-finite/undefined read rejection tested.
- Optional original exact input extraction and separate END-only isolated
  replay, same independent color oracle for the 16-pixel original-shaped draw.
- Existing MOV/MUL/ADD/TEX and packed RGB reference regressions remain.
  No multiplication/ADD/packed precision rules are generalized.

```sh
make -C fp-mov-reference test
make -C fp-mov-reference test-vulkan DEVICE_ARG=--require-cpu
# optional external ELF supplied separately, never executed:
python3 -B fp-mov-reference/public_dp3.py rsx_fp_static_test4.ppu.elf \
    fp-mov-reference/build/worker glslangValidator spirv-val --require-cpu
```

All verification uses cloud software Vulkan. No physical PS3, RTX,
full external ELF execution or gameplay/frame claim.
