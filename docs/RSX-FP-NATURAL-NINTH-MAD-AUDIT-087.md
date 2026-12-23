# Natural ninth MAD: explicit all-input refusal audit (0.87)

This is a refusal-only checkpoint. No ninth instruction is
retired; strict exact prefix remains three, experimental retired8,
UNCALIBRATED_ANALYTIC_SIN sticky. Prior observer behavior unchanged.

Original [public static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7
verified through all previous original fixture hashes and full
instruction stream boundaries. Actual ninth +0xf0 MAD words
{04001000,1c9d5404,00000002,0000aa02}; literal +0x100
{41100000,40a00000,00000000,00000000}; actual next +0x110 MOV
{01000600,1c9dc910,0001c800,0001c800} pinned only.
First 288 bytes SHA-256
d418782e6ea21928e2aabef149e0bb1f10268ce210e930b807ac69fb1b0067ff.

Decode: full R0, w mask8, default precision, full R1 source with
active z swizzle; literal operands active x,y => 9 and 5.
Actual expression R0.w=R1.z*9+5. On every previously admitted
Q8 coordinate pair, R1.z is the same tainted mathematical model
word 0xbf0108ca.

NVIDIA [NV_fragment_program MAD](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents component-wise multiply-add; this does not establish
physical RSX fusion/rounding behavior. Independent exact dyadic
midpoint-cell proof shows fused model result 0x3eed61cc (exact
mathematical sum), separately rounded product 0xc09129e3 then
sum 0x3eed61d0. The final words differ by four binary32 ULPs.
Neither candidate is selected; they are refusal diagnostics only.

Exhaustive 66,049 actual Q8 coordinate pairs: 58,049 refuse at
fifth MAD as before, 8,000 previously admitted pairs all refuse at
ninth MAD. **Zero** ninth admissions. The audit returns the
unchanged eighth observation plus the two hypothetical mathematical
words and refusal reason; execute() always raises Unsupported
and does not provide any ninth-step observation. R0.w remains
undefined. All prior full/half register projection, liveness,
conversion bounds and quality flags preserved. 2,304 single-bit
mutations and 288 truncations refused. Next MOV not executed.

## Isolated genuine host arithmetic probe

A separate validated SPIR-V compute probe supplied independently
uploaded actual model operands to the existing raw worker.
Identity input readback 4,104/4,104 words. For 1,026 repeated
actual operand tuples on CPU Vulkan llvmpipe LLVM 19.1.7,
explicit GLSL Fma (confirmed GLSL.std.450 Fma instruction) produced
zero fused-mathematical words and 1,026 separate-mathematical
words. Precise FMul/FAdd (confirmed NoContraction decorations)
also produced 1,026 separate words. Zero outside both candidates.
The discrepancy between explicit Fma request and fused mathematics
is retained, not used to select physical PS3 behavior. This is
an isolated host probe, **not** admitted natural-prefix execution.

Use `make -C fp-mov-reference test-natural-ninth-mad-audit` for
owned fixture; optional `STATIC4_ELF=/path/to/pinned.elf` checks original.
`test-natural-ninth-mad-audit-vulkan` additionally runs the isolated
host probe. No external binaries or original images bundled.
No full shader/frame/game/FPS assertion.
