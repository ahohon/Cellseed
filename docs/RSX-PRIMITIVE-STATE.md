# Explicit bounded primitive-control state (delta 0.41)

Opt-in `--lv2-cell-page-gcm-primitive-state` extends the bounded 0.40
transactional clear profile. No BEGIN_END, DRAW_ARRAYS, vertex fetch, shader
execution, topology rendering, flip/IRQ, host renderer or game frame.
Previous profiles unchanged.

Public ABI:
* [PSL1GHT commands_impl.h](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/librsx/commands_impl.h):
  SetPointSize writes raw FP32; SetPolygonSmoothEnable writes boolean;
  DrawVertexArray writes NI vertex invalidation count3, all zero, then
  BEGIN_END, VB_VERTEX_BATCH and END. InvalidateVertexCache also emits
  the ordinary single-register invalidation.
* [PSL1GHT NV40 register header](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/nv40.h):
  methods line stipple pattern factor low16/pattern high16, polygon stipple
  32 register words, vertex cache invalidate0x1714, vertex batch start
  low24 and encoded count in high8 (count minus one), polygon modes
  0x1b00/0x1b01/0x1b02.
* [RPCS3 method enums](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/gcm_enums.h)
  and [decoder](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/RSX/rsx_decode.h):
  line width fixed-point 1/8 pixels, point size FP32, boolean smooth/stipple,
  polygon modes, pattern words.

Bounded optional state admits positive finite point size <=64px, positive
line width <=512 eighth-pixel units, boolean line/poly smooth and stipple,
raw line stipple factor 1..256, three named front/back polygon modes,
full 32-word incrementing polygon stipple pattern at base. A single
ordinary vertex invalidation with zero operand or exact nonincrement
three zero words is admitted and counted explicitly. This scoped runtime
has no vertex cache yet, so the invalidation counter records a request,
not a real fetch or cache hit. Other nonincrement packets and other
primitive controls remain unsupported. State is staged along with prior
surface/clear and shader state; no committed changes on later unsupported
BEGIN_END/DRAW/flip or malformed packet.

Targeted test generates a real compact guest, 236 retired exit0, 12
primitive packets/45 words, 4 invalidations, every pattern word verified.
Thirteen rejected second batches including BEGIN_END, draw, flip, invalid
point/line/pattern/mode/boolean, invalidation payload/count, nonincrement/
truncated. Independent C++ checks all prior state, ref/get and no clear
effects, 629 assertions/14 cases. Earlier profile still rejects point size.

Public make test-public-first-draw PRIMITIVES_ELF=/path/to/primitives.ppu.elf
verifies untouched original #18574, guest PUT1554, GET1000, actual prefix
now stages point size5 and NI invalidate3. Exact next unsupported method
BEGIN_END header0x00041808 at IO0x1220 payload1 (POINTS), followed
in real guest-published bytes by DRAW_ARRAYS0x00041814 at IO0x1228 payload
0x03000000 (start0, count4), then END at IO0x1230 payload0. The independent
observer inspects these words and checks all 1,843,200 actual color/depth
words (7,372,800 bytes) unchanged after guest PUT is rejected as a whole,
no accepted batches, no clear commit, no vertex fetch or draw. GPU
execution of the 4-point scope requires a separate renderer transaction;
there is no synthetic success or shortened guest batch. External ELF and
binary captures not bundled.
