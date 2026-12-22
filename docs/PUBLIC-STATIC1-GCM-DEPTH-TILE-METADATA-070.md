# Public static1 diagnostic: Z32_SEPSTENCIL tile metadata (isolated 0.70)

This separate explicit capture-only opt-in `enable_gcm_depth_tile_metadata()`
extends the existing tile-info/bind profile. It admits the primary
compression tag 9 ONLY as a local backed descriptor and bound-bit record.
Primary witness: pinned RPCS3 commit 717274790b958e4383e6311b86243d21d65ba390,
[compression enum](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/RSX/gcm_enums.h#L346-L353),
[descriptor setter](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L735-L774),
and [bound bit](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L340-L351).
Primary name for 9 is CELL_GCM_COMPMODE_Z32_SEPSTENCIL. This does not
prove any physical compression, layout, stencil, depth test, or rendering
behavior. Only the tag is stored exactly; storage bytes are not touched.
Primary invalid canonical enum/value/alignment precedence still applies.
Mode0 remains admitted; modes7/8/10/11/12 remain valid-but-unmodelled
explicit stops, as are main-memory, out-of-range and noncanonical values.
Old tile-info and bind profiles still refuse comp9.

The new profile is **mutually exclusive** with raster state in either
admission order. All transform, shader, vertex, surface, clear, primitive,
point-bridge, draw-prefix and headless rendering paths derive from raster
state. Their enabling calls therefore fail before changing state. An
additional service guard refuses accidental coexistence. No renderer is
installed or invoked; no tile data interpretation, pixel copy, packed
guest tile getter or frame output is implemented. Binding is a descriptor
bit only, not a physical operation. The old exact renderer routes are not
weakened.

Owned tests exercise actual SetTileInfo and BindTile imports through
8-argument preserving synthetic thunks. They verify exact comp9 record,
bound bit, descriptor replacement retaining bound state, primary
canonical invalid enum6/13, other valid compressed modes 7/8/10/11/12,
main/range/width/old-profile atomics and reverse raster exclusion.
Memory snapshots include VRAM, context, FIFO, quota and debug metadata.
346 exact checks. Normal `make test-gcm-depth-tile-metadata` runs them.

Original public static1 ELF SHA256
1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c,
RPCS3/ps3autotests commit b5cff063354cbfaa8027621f39561e4a2a1543dc,
not bundled or modified. Actual second SetTileInfo at retired30450:
index1/local/offset0x780000/size0x3c0000/pitch0x1400/comp9/base0/bank3
returns0 after30451; actual BindTile index1 at30468 returns0 after30469.
Both original records are admitted and bound metadata. Actual guest
continues to display setup and sysutil registration, then naturally stops
at unhandled cellGcmSetFlipHandler NID0xa41ef7e8 pc0x1ff00e8
r3=0x300e0 after50867 retired,126 imports,277 TTY bytes. Neither handler
registration nor delivery is fabricated. Actual GCM context unchanged,
GET=PUT0x1000, FIFO bytes0, accepted publications0, no renderer.
No frame or game/performance claim.

Optional `make test-public-static1-depth-tile-metadata STATIC1_ELF=path`
runs all prior actual profiles plus two deterministic new traces. Requires
the previously verified STWX dependency (core SHA
4c91cfe727f352a5d4da55825c5e1fe736b52760869e212ce2fdd2d1845bb19d).
