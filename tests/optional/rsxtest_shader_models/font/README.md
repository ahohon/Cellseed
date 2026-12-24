# Optional ideal debug-font renderer (experimental proof only)

An independently tested, bounded in-memory reference for the exact shader shape
and explicit state of the unchanged, openly distributed PSL1GHT RSXTest sample at
upstream commit 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca.
Original guest ELF SHA256 b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b.
No commercial game binary, external process, host writes, actual GPU or display
presentation, parser/LV2 patches, hardware calibration, or default-build changes.
No downloaded data is bundled with this source-only archive.

## Witness and state

The separate read-only observer captured font memory during the original guest's
second PUT; retired 5,212,038 instructions, 153 imports, GET 0x1030, PUT 0x1cec.
After the actual strict refusal, 815 FIFO words, 1024 label words, original
mesh/font backing and guards were all unchanged. The source-audit script verifies
the captured atlas and exact compiled microcode against the public source build.
The entire queued stream SHA256 is af75b5285dd606a0b8ad0f8aa165af820c7e527ace11bff4c9b93eb654620693.
Exact expected witness hashes are listed separately.

Font state in FIFO: 0x1b8c 0x314 [0x03020302,0x03030303]
(SRC_ALPHA,ONE_MINUS_SRC_ALPHA); 0x1b98 0x320 0x80068006 (ADD);
0x1ba0 0x310 1 (blend on); 0x1ba8 0x374 0 (logic off);
0x1bb0 0xa74 0 (depth test off); 0x1bb8 0x1e9c [0,0];
0x1bc4 0xb80 VP 12 words; 0x1bf8 0x1ff0 0x109;
0x1c00 0x1ff4 0x4021; 0x1c08 0x1ef8 0x20ffff;
0x1c10 0x8e4 0xee62b81; 0x1c18 0xb40 1; 0x1c20 0x1d60 0x02000440;
0x1c28 0x1a00 [0xee5eb00,0x0001a129]; 0x1c34 0x1a10 0xaaff;
0x1c3c 0x1a18 0x00800080; 0x1c44 0x1840 0x00100080;
0x1c4c 0x1a0c 0x80060000; 0x1c54 0x1a14 0x02052000;
0x1c5c 0x1a08 0x10010101; 0x1c64 0x1740 0xc32;
0x1c6c 0x1680 0xee5ba80; 0x1c74 0x1760 0x822;
0x1c7c 0x16a0 0xee59a00; 0x1c84 0x174c 0x1042;
0x1c8c 0x168c 0xee55980; 0x1c94 cache NI 3 zero;
0x1ca4 BEGIN QUADS, 0x1cac DRAW_ARRAYS 0x0f000000, 0x1cb4 END.
Subsequent cache and release label commands are not modeled here.

API consumer must independently prove all relevant state (including unresolved
reset-state toggles). Draw.model is an explicit opt-in assertion of the documented
profile, not a way to infer missing state from its absence. Default Disabled refuses.
Only immutable inputs, bounded rectilinear equal-depth affine quads, F32 BE x3/x4/x2,
normalized constant color and binary source alpha, B8 128x128 repeat/linear texture,
XRGB full RGB mask, untouched X and Z24S8, and private staged writes until success.

## Shader and math scope

VP MOV position/color/UV with explicit implicit position W=1. FP TEX R1.w;
SLE NODST.x R1.wwww literal 0.5 updating predicate; masked MOV R0.xyz and R0.w
only if EQ. Explicit ideal zero temporary register model is supported by
NV_fragment_program, section 3.11.1.2:
https://registry.khronos.org/OpenGL/extensions/NV/NV_fragment_program.txt
The Cg program explicitly yields zero if sample alpha <= .5 and the raw control
maps R0 to color. This is NOT a physical PS3 guarantee of initial register state.
The GL 2.1 filtering convention switches LINEAR mag / NEAREST_MIPMAP_LINEAR min
at log2(rho) = .5, so actual affine footprints rho≈1.000000953675226 select
ordinary LINEAR in this ideal model; conservative squared rho <= 2 checked.
https://registry.khronos.org/OpenGL/specs/gl/glspec21.pdf (section 3.8.9).
No RSX texture precision, hardware quantization, clipping, other filter modes,
perspective, arbitrary quad topology, nonconstant color, partial alpha, depth
write, or other shader support. The exact raw program whitelist is not a general
decoder. No text/font substitute: actual guest positions, UVs and atlas consumed.

## Reproduction (Linux optional GMP)

Build:
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow font_draw.cpp test.cpp -lgmpxx -lgmp -o font-release
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -Wall -Wextra -Wpedantic -Wconversion -Wshadow font_draw.cpp test.cpp -lgmpxx -lgmp -o font-sanitize

Run with witness directory, offline prior sphere+donut exact-model RGB and
big-endian 24-bit depth, then an output prefix. The test synthesizes only X and
pitch guard markers in its private attachment; neither is guest data. It compares
all padding, X, depth/stencil bytes against pristine input.

./font-release WITNESS mesh-before.rgb.bin mesh-before.depth.bin result
ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ./font-sanitize WITNESS mesh-before.rgb.bin mesh-before.depth.bin result-asan
python -B oracle.py WITNESS mesh-before.rgb.bin result
python -B source_audit.py PSL1GHT-SOURCE WITNESS

Proof: 4 actual quads, 288 covered samples, 201 transparent, 87 foreground and 87
changed pixels. Independent Fraction oracle recomputes every sample via exact
affine interpolation, RN32 and independent tent kernel, CC/predicate, four RGBA
words/mask, RGB source-over and every final RGB byte. Release/sanitized raw,
traces and logs are identical. Twelve invalid/refusal scenarios preserve the
entire 7,407,360-byte original attachment; three are late after 216 fragments.
No accepted original PUT, actual rendered guest frame, calibrated output, or
God of War III support follows from this offline proof.
