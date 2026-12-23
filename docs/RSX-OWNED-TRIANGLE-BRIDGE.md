# Owned guest strict-interior triangle-list readback

This opt-in experiment generalizes the previous owned POINTS transaction
to small uncompressed TRIANGLES (NV4097 BEGIN_END mode 5) independently
of the published primitives-specific fourteen-ordinal descriptor table.
The existing pinned original and static1 capture are not reclassified.
The latter still refuses the compressed depth clear at IO 0x1124.

The mode 5 and DRAW_ARRAYS byte method 0x1814 are documented by the
[public PSL1GHT RSX SDK](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librsx/commands_impl.h)
and the [public RPCS3 register definitions](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/gcm_enums.h).
No third-party source is copied. The existing owned matrix VP and identity
FP are evaluated through the existing guarded CPU reference adapter.

Explicit host API enable_owned_triangle_bridge(renderer), never
installed by CLI, admits only three vertices per BEGIN/END, up to two
scopes in one complete publication. Existing frozen-state, source and
attachment checks, private staging, padding, and transactional GET/REF
updates apply unchanged. This host model requires exact integer screen
vertices, nondegenerate triangles, W=1, window Z=0, identical decoded
UNORM8 colors at all three vertices, no smoothing/stipple, no boundary
sample ties, no unbounded target or alias. No interpolation or edge-tie
rounding is inferred. Strict interior pixel centers are selected by
integer signed-area tests. Physical PS3 rasterization is not calibrated.

The generated owned ELF copies vertex attributes, shader bytes and the
FIFO table using real PPU instructions to guest local/IO-backed memory,
then executes the actual PUT store. A separate observer reads actual
committed local color/depth/padding and compares the two triangles with
an independent right-triangle half-plane oracle. The PPM is a direct
RGB conversion of this guest color backing, not a separately rendered
illustration. Rejected cases leave the complete attachment bytes,
GET/REF, committed draw count and publication count unchanged.
No flip, frame timing, external homebrew or game execution is claimed.

Run make test-owned-triangle-bridge. The preview is written to
build/owned-triangle-guest.ppm.

## Observed owned guest result

The successful fixture has 952 retired guest instructions, two imports,
guest exit 0, and a real PUT STW 0x92560000 at PC 0x18104. The first
observed post-publication PC is 0x18108, retired 945. The 144 live FIFO
words (576 BE bytes) from IO 0x1000 through 0x123c have SHA-256
658ab751ede411625c7b7b76a55fdbb3b52d7559618ac5c9e1e54aa5a4bfa326.
GET = PUT = 0x1240, REF = 0x11223344. Two triangle interiors commit
975 orange and 633 cyan samples, 2,488 clear, 5 equal-depth overlap
samples retain the first orange value. The complete active ARGB and Z/S
words (16,384 bytes per attachment), and every inter-row padding byte,
match the independent observer. Native color ARGB SHA-256:
13637b9f2869e420e50eb6e1596a4d873369ff604dbd5d8021e8ae17a4eb1803.
This is newly generalized owned guest geometry, not an actual public
application, physical GPU screenshot, or commercial gameplay.

The separately enabled successor [owned texture bridge](RSX-OWNED-TEXTURE-BRIDGE.md) retains the prior triangle rollback semantics and is not an implicit renderer.
