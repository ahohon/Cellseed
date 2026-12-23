# Natural eighth ADD: bounded tainted mathematical propagation (0.86)

Separate experimental CPU observer extends the 0.85 half projection.
Strict exact prefix remains three; prior SIN taint and every prior
rounding qualification are retained. The next actual MAD is not executed.

The original pinned [public static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7
was checked through all earlier authentic fixture hashes and full
instruction stream boundaries. Actual +0xd0 ADD words
{03001802,1c9d7404,00000002,0001c800}, literal +0xe0
{bf000000,00000000,00000000,00000000}. Actual next +0xf0 MAD
{04001000,1c9d5404,00000002,0000aa02}, literal +0x100
{41100000,40a00000,00000000,00000000}, both pinned and refused.
First 272 bytes SHA-256
17e22fa64b29be9e685696add8e04b84fee275e89b3719a5d81d5e6396cb9609.

NVIDIA [NV_fragment_program](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents component-wise ADD and register storage precision.
The public [RPCS3 register decoder](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/Program/RSXFragmentProgram.h)
was used as a decode cross-check, not a physical rounding oracle.
No reference code transplanted.

Actual destination full R1, zw mask12, default precision, full R1
source with active swizzle wz, literal source xx => -0.5. Both reads
come from immutable prior R1; result R1.zw = old R1.wz - 0.5. This
prevents an overlapping sequential-write bug. No read of H4 or
uninterpreted full R2/R3. R0 and R1.xy unchanged. H4.xy, H4.zw
undefined state and conversion bounds remain intact. Global analytic
SIN taint retained; no physical RSX behavior inferred.

Round two exact rational dyadic sums to IEEE binary32 nearest-even;
independent neighboring midpoint proof gives result words
0xbf0108ca / 0xbf052bf3. Both mathematical nearest-even and
toward-zero would select the same words on this particular domain,
not a hardware rounding selection. The analytic propagation error
bounds relative to mathematical sin(31) times each binary32 literal
minus 0.5 are 1.59121765699e-8 / 2.07088168344e-8; these are not
physical PS3 errors.

All 66,049 Q8 input pairs checked. Exactly 8,000 admit as before;
58,049 refuse at the fifth actual MAD. 16,000 newly modeled R1.zw
words; 2,176 bit mutations and 272 truncations refused. Strict
verified_prefix3, modeled retired8, next actual MAD +0xf0 unsupported.

## Isolated genuine Vulkan diagnostic

In 1,026 preflighted agreement-coordinate pairs, independently
supplied prior modeled R1 words were uploaded to the existing raw
storage-buffer compute worker. Identity readback 4,104/4,104 words;
actual ADD compute result 2,052/2,052 updated R1.zw and 2,052/2,052
inherited R1.xy match the mathematical model exactly. GLSL compiled
to SPIR-V, validated using spirv-val; result contains precise
NoContraction OpFAdd. CPU Vulkan device: llvmpipe LLVM 19.1.7.
This is isolated arithmetic on supplied model operands, **not**
a Vulkan execution of full natural prefix, real PS3 GPU or game.

After cloud reset the toolchain was restored by extracting only
official Debian trixie packages in the workspace. Debian InRelease
signatures checked using sqv and system archive keyring; Packages.xz
and each package SHA-256 verified against its signed index. No system
package install or user computer changes. Tool binaries, external
fixtures and reference implementation are not bundled.

Run `make -C fp-mov-reference test-natural-tainted-add` to validate
owned fixture; optional `STATIC4_ELF=/path/to/pinned.elf` checks
original. `test-natural-tainted-add-vulkan` additionally runs the
isolated probe with functional local Vulkan CPU ICD, compiler and
validator. No full shader, real scene, game or FPS assertion.
