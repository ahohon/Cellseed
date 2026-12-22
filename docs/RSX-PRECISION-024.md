# Cellseed 0.24: preserving strict and measured precision regressions

## Observed hardware result, not a game frame

The 0.23 reference uses finite full-float guest shader MOV/TEX/MUL, a
synthetic 4×4 offscreen color attachment and a separate independent integer
golden. No console game, real RSX hardware, gameplay FPS or broad RSX arithmetic
accuracy is established by this test.

The first Windows RTX 4070 run (Vulkan 1.4.351) passed the five input-only
cases (80/80), then stopped on `fetch_product`, 12/16 exact UNORM8 pixels.
Pixels 8, 9, 12, 13 returned `85030385` (RGBA bytes) instead of the original
nearest-integer golden `85040485`. Exit code was 1. The original golden is
retained unchanged. The later precision diagnostic intentionally did not
stop at the first discrepancy and reported the following hardware results:

| Separately measured result | RTX 4070 |
| --- | ---: |
| Original strict nearest UNORM8 | 116/128 |
| Original five varying-input cases, strict nearest | 80/80 |
| Texture sample binary32, enclosing values | 48/48 |
| Texture sample relative precision budget | 48/48 |
| Texture MUL binary32 (correctly rounded measured operands) | 48/48 |
| Explicit nearest conversion to UINT8 attachment | 48/48 |
| Complete accepted diagnostic evidence | 128/128 |
| Constant SFLOAT32 exact | 16/16 |
| Maximum relative sampling error | 5.91389835e-8 |

The constant UNORM control reproduced the nearest difference independently
of guest TEX and MUL. The precision diagnostic exited 0; **116/128 remains
its exact-nearest UNORM result**, not 128/128. In the initial Linux llvmpipe
run, legacy strict nearest was 128/128; sample relative budget, MUL and
explicit UINT were 48/48; stricter sampled-adjacent binary32 was only 12/48,
with max relative sample error 9.872019292e-8. Replacing a shader with a
wrong constant deliberately produced only 36/48 validated MUL pixels and
exit 1, even though its separate explicit UINT probe stayed accurate.

## Why the exact-nearest byte differs

The independent guest texture palette for the affected texel is
`(242,129,7,140)`. The terminal operation is `R0.xyzw*R0.wzyx`:

- R and A: `242*140/255 = 132.862745...` in byte units; nearest 133.
- G and B: `129*7/255 = 3.541176470588235...` in byte units; nearest 4.
- The latter is not a half-integer tie. Even the tiny float precision
  differences are far smaller than the gap from 3.5.

The Khronos Vulkan specification, [Fixed-Point Data Conversions]
(https://docs.vulkan.org/spec/latest/chapters/fundamentals.html), defines
floating-point to UNORM quantization using either adjacent integer. It
recommends nearest but does not require that direction; exactly integral
values must be returned unchanged. Thus the channel bytes 3 and 4 can both
be legal given the measured shader result, but 2 or 5 cannot. The same
chapter specifies precision for fixed-function computations outside shader
execution (about one part in 10^5). The additional adjacent-f32 sample
count is reported separately, not used as a broad fixed-function mandate.
The [Vulkan SPIR-V environment, precision of individual operations]
(https://docs.vulkan.org/spec/latest/appendices/spirvenv.html) specifies
correctly rounded non-relaxed `OpFMul`. The original module contains
`OpTypeFloat 32`, `OpImageSampleExplicitLod`, and `OpFMul`, without
`RelaxedPrecision`. The sampled-image decoding flow is described in the
[Images chapter, Image Reads](https://docs.vulkan.org/spec/latest/chapters/images.html).

The unchanged guest modules pass the FP32/explicit UINT8 controls and a
constant reproduces the UNORM difference, so the tested mismatch is
localized to the Vulkan output conversion/export path, not demonstrated
wrong texture address, swizzle or shader multiply. This does not establish
all internal driver behavior: the SFLOAT32 and UINT8 target formats use
separate Vulkan pipelines, and the explicit-quantized shader is a diagnostic
variant. It is not a change to the original guest output implementation.

## Regression policy (0.24)

1. `replay.py`, `test-vulkan`, and all original byte golden comparisons stay
   exact-nearest; they **must fail** on any wrong byte. There is deliberately
   no global `±1` tolerance switch. The standalone precision diagnostic is
   the separate way to investigate a potentially legal conversion variant.
2. Before describing a texture MUL non-nearest byte as supported, require
   independently expected source texel and swizzles, measured pre-MUL
   binary32 sampled value, measured post-MUL binary32 value and measured
   explicit-nearest UINT8 output from bounded probe configurations of the
   unchanged input capture. Texture and shader bytes must be validated,
   and the explicit nearest must still match the old rational golden.
3. For each channel, the original output byte must be one of the two integers
   enclosing **the measured** finite normalized post-MUL float multiplied by
   255 (only one if integral). For MUL use the correctly rounded enclosure
   of the measured operands' product, not the fixed-function texture budget.
   Never synthesize measurements from expected shader data to make a hardware
   comparison pass; fail if probes are absent or inconsistent.
4. Keep exact-nearest counts and accepted evidence counts distinct. A
   legitimate non-nearest report can be a precision diagnostic pass but
   cannot be advertised as an exact pixel match. A real sample, swizzle, MUL,
   integer-golden or out-of-interval failure remains a failure.

`fp-mov-reference/precision_policy.py` implements the bounded numeric checks
for portable verification of complete TEX+MUL evidence. It does not collect
or certify probe provenance. `require_strict_rgba8` is the actual strict
comparison used by `replay.py`. The added CPU-only policy tests cover all
65,536 pairs of byte values, both enclosing byte predictions (130,560
models), malformed/incorrect samples, wrong arithmetic even where byte
neighbors match, exact endpoints, wrong explicit-nearest UINT output, and
rejection by the legacy comparator of the RTX non-nearest result. The
modeled inputs in these CPU tests are not fresh hardware measurements.

## Reproduction

```
make -C fp-mov-reference test
make -C fp-mov-reference test-vulkan DEVICE_ARG=--require-cpu
```

The optional native precision test uses a separate published diagnostic
package (Windows ZIP includes executable, immutable guest captures, original
SPIR-V, seven validated probe SPIR-V and checksums; source ZIP includes
standalone renderer, diagnostic executable source, generator and build
instructions). It selects exactly the discrete NVIDIA GeForce RTX 4070
under Windows, with CPU fallback disabled. Linux `--require-cpu` is supported
in the source-built harness. The actual Windows run used the package below,
not the ordinary legacy `replay.py` entry point.

| Package / SHA-256 | Bytes |
| --- | ---: |
| `Cellseed-FP-MUL-Precision-Windows-x64.zip` / `d91678af1335004e55a9e233305c3543f2d109217925f611c94ad01ffaa0b9b6` | 247003 |
| `Cellseed-FP-MUL-Precision-source.zip` / `bd8e0855a9648b3f0a2a352a761e583cfa9e834196e307215dbdc921a1f1c646` | 17857 |
| Executable `Cellseed-FP-MUL-Precision.exe` / `c8d72be98fd22f2026fe1d38a45f506804d82feb250e3718e4e13d04a1a5f934` | see ZIP manifest |

All 40 original guest data/SPIR-V files from the previous
`Cellseed-FP-MUL-Windows-x64.zip` remained byte-identical. Its SHA-256 was
`719daa03f53cb876a4726966e894f56ecf6c8f2cce7e15eb238956a33198fe5c`. The
source package refers to Cellseed 0.23 and the local Vulkan SDK + Zig 0.14.1;
no Vulkan driver/compiler binaries are bundled. From an extracted native
package in a new directory on Windows:

```powershell
Set-Location -LiteralPath 'C:\path\to\Cellseed\Cellseed-FP-MUL-Precision-local-test'
cmd /c RUN-FP-MUL-PRECISION.cmd
$LASTEXITCODE
```

The launcher retains `native-FP-MUL-Precision-output.txt` and refuses to
overwrite that journal on a second invocation. It does not install software,
modify drivers or use any commercial game files. Review both
`LEGACY STRICT_NEAREST` and the separate `DIAGNOSTIC PASS`/`FAIL` summary.
