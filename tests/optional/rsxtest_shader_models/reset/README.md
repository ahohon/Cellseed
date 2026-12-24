# RSXTest reset state and explicit ideal-RNE reference profile

## Primary reference versus hardware fact

Pinned open RPCS3 implementation:
https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/rsx_methods.cpp
Its initial state routine explicitly assigns the listed toggles in the block
described as initialization commands provided by cellGcmInit. Cross-check
register offsets:
https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/gcm_enums.h
These are statements about a public emulator implementation, not experimentally
verified PS3 hardware reset values. Its initialization and subsequent reset
procedures are distinct; do not infer fresh init on flip, PUT, cache invalidate,
or a parser refusal. No source licensed/verified as a physical RSX reset dump
was found. Do not copy reference code; only independently implement selected metadata.

Method | Meaning | Reference init | Genuine sample writes (both publications)
---|---|---|---
0x183c | cull face enable | 0 | absent
0x0310 | blend enable | 0 | 1 at 0x1ba0 for font
0x0304 | alpha test enable | 0 | absent
0x0374 | logic op enable | 0 | 0 at 0x1ba8 for font
0x0328 | stencil test enable | 0 | absent
0x0348 | two-sided stencil test enable | 0 | absent
0x0300 | dither enable | **1** | absent
0x036c | MRT blend enable mask | 0 | absent

The pinned PSL1GHT 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca
header ppu/include/rsx/nv40.h calls 0x328/0x348 stencil BACK/FRONT enable;
RPCS3 names them stencil enable/two-sided stencil enable. Do not infer the
physical semantics of individual bits from legacy naming; both zero in the
reference and absent in the original guest. Source setDrawEnv establishes
viewport/scissor/depth test LESS/write, smooth, front face CCW, color/MRT mask.
Neither it nor debugfont printStart emits any initial six-toggle configuration
or dither. The font enables blend, disables logic/depth test, restores blend/depth
after the second PUT, not before. Actual first PUT is six semaphore packets.
Owned actual first and second FIFO captures, hashes pinned in audit.py, allow
independent per-method expansion and verification of all 232 packets and 827
words. No fabricated guest methods, no source changes. The script additionally
checks 29 font state/scope/label packets. WriteBackendLabel in pinned PSL1GHT
commands_impl.h maps slot to 16*index and swaps byte positions; actual
0x1d6c value0xfe0, 0x1d70 value0x10000 -> slot254 release1.
This is a backend label after all font work, not display flip, so label must
not update if any later verification or private rendering fails.

## Quantization policy

GL 2.1 §4.1.9 (PDF p225):
https://registry.khronos.org/OpenGL/specs/gl/glspec21.pdf
The API starts with dithering enabled and permits multiple implementations.
For a color component scaled to framebuffer level x, the GL-style permitted
set is max(0,ceil(x)-1) and ceil(x). The selection may depend on window x/y.
This is a mathematical/API reference, not a PS3 ROP hardware model.
No primary NVIDIA/RSX physical dither algorithm/pattern/location calibration
was identified. Even exact integer endpoints need not be invariant under
the mathematical allowed set; actual RGB differences cannot be ruled out.

Important: the existing RNE quantization can be explicitly selected as a
deterministic ideal nearest-even adjacent-level function. The membership is
mathematically immediate: nearest integer lies in floor/ceil for nonintegers
and equals ceil for integers. audit.py checks 72,936 rational values including
exact/tie/endpoints. This is a declared model, not an actual spatial dither
implementation. It preserves raw dither=1 and labels all affected output
UNCALIBRATED_DITHER_QUANTIZATION. Do not force raw 0 to pass a gate or claim
that hardware uses the same quantization. No measured impact size.
A strict physical policy still refuses missing state and unmodeled dither=1.

## Explicit metadata initialization and ownership

- Default strict profile leaves unknown registers unknown. Original second PUT
  must still reject with no callbacks or state/attachment/label mutation.
- Dedicated opt-in reference-init/ideal-RNE profile only at a genuinely owned,
  successfully validated fresh GCM context allocation/init. Record generation,
  exact reference pin, raw register bits, source provenance per register
  (unknown, reference init, guest packet), selected ideal dither model.
  No synthesized packets, packet counts, missing-method acknowledgement,
  host access, title recognition/ELF special case, or invented guest init.
- No resetting metadata on arbitrary batches, draw, cache invalidate, flip,
  or model refusal. The initialization fact belongs to context generation;
  no carry-over to a distinct context. Later authentic validated writes override
  that one register and record packet provenance; unknown other state remains
  unknown. Never overwrite authentic dither=1.
- Geometry gate validates all six toggles and MRT blend0, dither bit/model,
  full previously established geometry state and captured source spans.
  Font gate requires actual blend SRC_ALPHA/ONE_MINUS_SRC_ALPHA ADD, explicit
  blend1 and logic0 and depth off, complete texture/format/VP/FP/arrays/QUADS,
  full parser transaction, bounded attachment ownership. Reference state alone
  does not stand in for these explicit font transitions.
- Each draw stage uses the validated effective snapshot; taints are staged and
  commit only with whole successful batch. Distinguish reference-init taint,
  dither quantization taint, ideal vertex/fragment/raster math taints. Keep sticky
  metadata on committed context/readbacks/screenshots; never imply PS3 equality.
  Reject unknown/reserved register writes and nonprofile values before commit.
- Full transaction uses private color/depth/FP literal/label staging, immutable
  captured data, ordered draws then release slot254. On any failure, restore all
  committed metadata and bytes, preserve existing GET and planned PUT behavior
  under prior interface, zero callbacks. If callback execution is staged, no guest
  visible output until all validations and renderer operations succeed.

## Controls

policy_demo.py is independent immutable metadata design/negative-control
simulation, not integrated parser or renderer code. It covers strict unknown
refusal, explicit all-off success, strict dither=1 refusal, reference profile raw
dither=1, staged taints, invalid values for all eight toggles, unsupported
non-profile enabled states, late refusals after geometry, missing explicit font
blend/logic transition, missing unrelated state, stale context generation,
backend failure, override precedence and sticky taint after subsequent writes.
The optional production bridge now exposes
`enable_rsx_reference_init_ideal_rne()` after the indexed renderer is selected.
At successful first-segment GCM initialization only, it records the context
identity, eight raw toggles and origins from the pinned public reference.
Actual validated guest writes override their own origins; fresh initialization
does not fabricate FIFO traffic. The renderer is required to use the declared
ideal RNE model, not an actual spatial dither implementation. Reference and
dither uncertainty remain distinct sticky bits on the committed indexed
metadata. The default strict bridge does not gain these assumptions.

`make test-public-psl1ght-rsxtest-reference-init` (after the existing source-only
witness/raster targets) tests authentic authored guest PUTs without toggle
packets and with all eight explicit overrides, invalid dither/MRT, strict
missing toggles, late unsupported packet and callback refusal. Raw outputs
match the previously verified ideal indexed sphere. The reference-init
preflight target additionally runs unchanged original RSXTest through the
genuine font QUADS boundary, comparing guarded color/depth/FP/mesh/atlas
and label memory and confirming no committed uncertainty after refusal.
This is not a physical frame or flip. An authored guest can explicitly establish all toggles;
a strict original physical-equivalence claim remains unavailable.

Run: python -B audit.py FIRST_FIFO SECOND_FIFO; python -B policy_demo.py.
No raw witness data bundled.
