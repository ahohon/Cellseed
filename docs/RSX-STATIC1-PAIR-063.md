# Complete original static1 VP+FP pair in bounded offscreen reference (0.63)

Both complete actual guest shader programs from the pinned public
[rsx_fp_static_test1.ppu.elf](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test1.ppu.elf)
are now decoded and executed as an unmodified pair in a separate
offscreen reference. This is **not execution of the ELF or its original
frame**: the input triangle, attribute data, matrix values, binding and
4x4 output are authored and explicitly bounded. No live GCM, physical PS3,
user RTX or game/FPS claim.

The ELF and complete 48-byte FP microcode pin/extraction details are in
[0.62 exact-half literal proof](RSX-FP-EXACT-HALF-CONSTANT-062.md).
The same pinned ELF's `.data` symbol
`_binary_vp_shader_vpo_start`=0x30654 / end=0x309b4 maps to file offsets
0x20654..0x209b4. The 0x360-byte VP container SHA-256:
`588973cc394cc7a023a4c4de67149847644456b39c899948a57e9401508fb564`.
Header eight BE words 0x1b5b,6,0x360,11,0x20,0x2e0,0x60,0x300.
Complete VP microcode at container offset 0x300, length 0x60 (96 bytes):
SHA `263b2000a7513eba69da0133dd1406d985703d580e4963eba7675242020323c4`.
The original has six instructions: full direct input1→COL0 and
input2→TEX0 MOVs, four direct input0/constant DP4s writing unique
POSITION lanes, constant rows c256..c259 (written in reverse lane order).
Original container metadata identifies objCoord, color, tex attribute
slots and modelViewProj rows. No instruction bytes or LAST are edited.
The actual FP is the two H MOVs plus constant slot described in 0.62.

## Independent bounded pair

The existing full-float direct VP parser/evaluator accepts the original
VP microcode; a separate shader-generation profile validates exactly six
instructions with the unique MOV destinations, full identity sources,
direct DP4 POSITION writes and correct constant-row association. No change
to the existing VP parser or arithmetic profiles. A different authored
counterpart uses another constant base and instruction order, proving
that the code and capture path are decoded rather than identified by hash.
All rows, position, color and TEX0 outputs must be defined. Existing exact
DP4 arithmetic checks are retained; the host worker restricts actual
matrix to identity or exact x translation 0.5/1.0, triangle geometry and
two exact TEX coordinate arrangements. The paired FP exact-normal/+0
binary16 guard still applies. No arbitrary projection, interpolation,
depth, viewport or unsupported precision claim.

The authored BE input packet contains 15 words: three Q8 position pairs,
three Q8 TEX pairs and three packed Q8 RGBA **source attribute** words
(low byte R; each channel divided by 256, not UNORM hardware mapping).
The triangle positions are (-1,1),(3,1),(-1,-3) with z=0,w=1;
TEX XY input is (0,0),(2,0),(0,2) or swapped. The color data is independent
from TEX (different source lanes and values). The GPU receives these
same position/TEX/color source words plus the four matrix rows. It never
receives the CPU-transformed positions, varying values or pixel oracle.

The separate optional renderer fixture ABI adds three raw source-color
words after the existing position/TEX + matrix region: 124-byte vertex
push range, within Vulkan's guaranteed minimum 128 bytes. Existing paths
have the new field empty and retain their prior push range. For this
profile the generator emits both COL0 and TEX0 varyings. The actual
original FP consumes TEX0; a **separate authored diagnostic fragment
shader** consumes COL0, solely to demonstrate that the otherwise unused
original VP output executes on GPU. It is not labelled original FP.

## Verification

Each of the independently authored pair and actual unmodified public pair:

- 5 scenes, each 3 vertices × 12 raw output float words: 180/180
  CPU POSITION/COL0/TEX0 words against independent scalar expressions.
- 80/80 RGBA8 GPU and independent CPU pixel oracle for five 4x4 draws:
  identity; 1- and 2-pixel x shifts from the raw matrix; swapped raw TEX0
  inputs; changed independent raw COL0 input. First-column/second-column
  clears move with actual matrix values. TEX swap changes the real FP
  output; color-only mutation leaves it unchanged.
- 48/48 RGBA8 additional GPU COL0 diagnostic samples: unchanged by TEX
  swap, changed by color-only mutation. This makes the original VP's
  color MOV independently observable despite the actual FP ignoring it.
- 15 invalid VP/constant/input captures rejected atomically with no
  partial stdout, plus two separate malformed new color push-ABI cases
  rejected before Vulkan setup. A complete valid input capture is
  rechecked unchanged.

The independent CPU oracle computes triangle barycentric interpolation
using exact fractions from CPU raw VP outputs and compares against separate
authored scalar source formulas. GPU executes translated shaders on actual
source data; this is not CPU rendering uploaded as a result.

The prior public original 720x480 PNG observation is still **not matched
as a frame**: the separately retained assumed-normalized-center check
finds 480/512 exact-half eligible pixels equal, 32/512 off by one. This
pair's authored viewport and UV orientation intentionally differ from
that public scene. There is no fitted physical rounding or hidden
conversion policy.

```sh
make -C vp-mov-reference test-static-pair
make -C vp-mov-reference test-static-pair-vulkan DEVICE_ARG=--require-cpu
# optional actual immutable ELF supplied separately, never executed:
make -C vp-mov-reference test-static-pair-vulkan DEVICE_ARG=--require-cpu \
    STATIC1_ELF=/path/to/rsx_fp_static_test1.ppu.elf
# preserve/recheck prior PNG observation, independently acquired pinned PNG:
python3 -B fp-mov-reference/public_half_constant_png.py rsx_fp_static_test1.expected.png
```

All GPU results use cloud software Vulkan. External ELF, source, shader
containers, PNG and captures are not bundled in the patch.
