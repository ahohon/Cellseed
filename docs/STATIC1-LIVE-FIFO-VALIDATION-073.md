# Public static1 live first-publication inspection (0.73)

Validation-only opt-in for the pinned, unchanged public
`rsx_fp_static_test1.ppu.elf` used by the earlier 0.71 capture.
This is not a GPU execution profile and does not permit or implement
compressed tile rendering. The original guest still stops at the first
attempted shader-bearing FIFO publication. The existing metadata-only
raster exclusion remains unchanged; no callbacks, clears, draws, flips,
IRQ, physical present, game launch or FPS.

The explicit `enable_static1_live_fifo_validation(expected)` host API
uses the existing 0.71 capture-only flip-handler setup. The caller must
independently supply the VP and FP bytes from the original shader-program
objects, and the six expected interleaved vertices. The optional target
extracts these values from the pinned external ELF and an independent
vertex layout oracle. No external ELF or shader binary is bundled.
The API cannot activate any existing raster pipeline.

At the authentic first publication boundary, the inspector reads the
mapped native guest FIFO [0x1000,0x127c), verifies its exact 45-packet
structure, method/count/increment mode and expected payloads, and validates
both registered display descriptors, both bound tile descriptors and
actual local memory backing. The shader and vertex source windows
are disjoint from the two actual tiled allocations and separately
checked byte-for-byte against the independent inputs. This is a narrow
explicit diagnostic, not general acceptance of all possible values.

Newly named scalar methods in this bounded trace include NV4097
BLEND_ENABLE (byte method 0x310, actual value 0) and TEX_COORD_CONTROL0
(0xb40, actual value 1). The final NV406E reference write 0x50 value 1
is observed but **not applied**. Method identifiers are independently
documented in the public [RPCS3 gcm_enums.h](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/gcm_enums.h)
(blob 311bc6a9ade662a12b25e947bef735544edefb30).
The observation is a single fully validated scope, TRIANGLES,
first=0 count=6, BEGIN at IO 0x125c, END packet at 0x126c through 0x1274.
A successful inspection publishes only the host diagnostic record;
the actual service returns its existing refusal. On a failed inspection,
no partially validated FIFO, VP, FP or vertex capture escapes; only the
first diagnostic error is retained.

Actual color attachments are offset 0 and 0x3c0000, depth offset 0x780000,
both tiles bound with metadata only, including compressed depth mode 9.
The guest's registered color target 1 and depth backing are checked but
never interpreted as ordinary linear pixels. No reinterpretation of
compression or tiling is implied. A separate logical untiled oracle may
be compared offline; that does not lift the live execution gate.

The pinned source SHA-256 is
1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c.
Expected actual capture SHA-256 values:
- FIFO 636 bytes: 3afba6c2fae3017a43d97b1c8daa6bbf7424ef7134b95b72b67fe38b74139858
- VP 96 bytes: 263b2000a7513eba69da0133dd1406d985703d580e4963eba7675242020323c4
- FP 48 bytes: 56285b1c8f217c7dd8714acb871b92e860e14cde02e2bc8f00c1b099310d6472
- vertices 144 bytes: a3f1a2b969e6a3d8d636b38c50f62a5ee9735380ba463022b655caefe78cd11f

Run `make test-public-static1-live-fifo-validation STATIC1_ELF=/path/to/original.elf`.
The actual guest is executed unmodified for success and legacy-baseline
cases; the remaining observer-only tests modify only test-instance guest
memory or registration arguments to exercise blend, coordinate control,
packet header, VP, FP, vertex data, draw count, attempted reference, and
display descriptor rejection. They compare full underlying sampled
backing ranges of both color allocations and shared depth before and after
the attempted publication, without interpreting pixels; GET and REF
remain 0x1000 and 0xffffffff, accepted publications zero.
