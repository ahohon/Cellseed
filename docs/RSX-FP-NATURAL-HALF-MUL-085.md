# Natural seventh H4.xy MUL: explicit half-model agreement (0.85)

This isolated CPU observer extends only the experimental 0.84 profile.
Strict verified prefix stays three, and all prior rounding qualifications
and UNCALIBRATED_ANALYTIC_SIN remain sticky. There is no physical
hardware calibration or live backend, and no full shader/frame/game claim.

The original pinned [public static4 ELF](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test4.ppu.elf)
SHA cc8a30f3816115262745f69005f362fa274e3604f13bde1a1e08e723f756c6f7
was checked through all prior authentic fixture hashes and full instruction
stream boundaries. Actual +0xb0 MUL row words
{02000688,1c9dc804,00015c02,0001c800}, literal +0xc0
{00000000,00000000,3fc00000,3f800000}.
Full 240-byte prefix SHA
5182dde4c9150fe346a52a63828db55994eb3dcf4531f5cc407cd6f95c526eab.
The actual next +0xd0 ADD and +0xe0 literal are pinned but unsupported.

Primary NVIDIA [NV_fragment_program §§3.11.4.1–3.11.4.2](https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt)
documents the five exponent and ten fraction bit storage representation,
default operation precision from the destination, source conversion, and
two adjacent candidate values for an unrepresentable result; it does not
establish actual PS3 selection. Published
[RPCS3 RSXFragmentProgram.h](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/Program/RSXFragmentProgram.h)
gives the destination bitfield and half-register flag used as a decode
cross-check; [its fragment decompiler](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/Program/FragmentProgramDecompiler.cpp)
describes distinct host half conversion approximations. It does not imply
physical equivalence. No reference code transplanted. Reference source
SHA-256s: NVIDIA text 209c93b43c1be992549b9edc739ab68c2977d615db41ce5bc9cca76a9ab477d1;
RPCS3 header 783a1d7b9f68dc6262c08dfa5aefd7563a9478b8b78ecb132e5d4dfab2ed20e5;
decompiler ab72bd3b11b66fb8d24e92bf865a6a226593fa9ec623a7c887a2fc7134504571.

Decode: destination H4 (half flag bit7=1, index4), xy mask3,
precision field0, full R1 source with identity swizzle, literal source
active z,w => 1.5,1.0. H4.xy receives R1.xy multiplied by those values.
No read of R1.z/w (tainted analytic SIN products) on this row. Global
taint nevertheless remains. H4.zw undefined. The observer retains only
the two prior fully interpretable full registers R0/R1, and withholds
the R2/R3 interpretation rather than manufacturing register aliases.
No full-register alias read is permitted after this boundary.

Exact rational conversion within nonzero normal magnitude [1/8,1]
returns nearest-even and toward-zero binary16 encodings and both
bounding representable words. Every admitted x and 1.5*x is exactly
half-representable. For y, multiplying by 1.0 preserves the source
whether source-half conversion or destination-half conversion is used.
Independent neighboring-midpoint tests certify agreement for both
RNE and RTZ arithmetic models; a physical device could select the
other adjacent value. That uncertainty is exposed (not hidden) in the
conversion bounds. No hardware rounding model selected.

66,049 actual Q8 coordinate pairs checked. Exactly 8,000 admit as in
0.83/0.84, 58,049 refuse at fifth MAD. 16,000 modeled H4.xy words
agree between RNE and RTZ; 13,120 are exactly representable and 2,880
nonexact words retain explicit adjacent-half bounds. 192 independent
midpoint/tie/adjacent checks; 1,920 single-bit mutations and 240
truncations refused. Inherited R0/R1 liveness verified. The exact original
next ADD remains refused, modeled retired7, verified_prefix3.
No Vulkan validation in this CPU-only checkpoint.

Run `make -C fp-mov-reference test-natural-half-mul` for the
owned fixture or pass `STATIC4_ELF=/path/to/pinned.elf` to validate the
original. No external binaries or reference implementation code bundled.
