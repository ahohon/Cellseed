# Public static1 diagnostic: unbound tile information (isolated 0.68)

Optional `enable_gcm_tile_info()` extends the explicit capture-only tiled
pitch profile. The library-qualified `cellGcmSetTileInfo` NID 0xbd100dbc
uses eight canonical arguments in r3..r10:
u8 index, u8 location, u32 offset, u32 size, u32 pitch, u8 comp, u16 base,
u8 bank. No change to default CLI or earlier opt-ins.

Primary witness: pinned RPCS3 commit 717274790b958e4383e6311b86243d21d65ba390,
[SetTileInfo](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L735-L774),
[error enum](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.h#L6-L14),
and separate [BindTile](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L340-L351).
Primary canonical invalid precedence: index >=15, base>=2048 or bank>=4
returns INVALID_VALUE 0x80210003; non-64KiB offset/size or non-256-byte
pitch returns INVALID_ALIGNMENT 0x80210004; location>=2 or comp outside
0 or 7..12 returns INVALID_ENUM 0x80210002. Returns sign-extended error
codes consistent with this HLE ABI. No descriptor change on error.

This narrow model admits only initialized-main-context, backed local
uncompressed, nonzero-size, nonzero discrete pitch records. Values
outside that subset, including noncanonical registers, valid compressed
modes/main memory, range overflow, zero or unsupported pitch, stop rather
than synthesizing success. The private 15-slot table stores all eight
fields (index as slot), with exact replacement and request count. These
are **unbound** descriptors. The primary implementation also publishes a
packed record through its guest tile-information getter; Cellseed's
getter remains unhandled, so no table address or packed record is
invented here. All guest memory, existing FIFO state, debug metadata,
and VRAM probes stay unchanged. No actual tile binding, tiled surface
mapping, compression, host renderer, or physical-console claim.

Owned fixture uses an eight-argument preserving real FStub thunk and
calls the actual import. Tests cover three successful records (slot 0,
slot 14, replacement slot 0 including max legal base2047/bank3),
11 canonical invalid and error-priority cases, eight noncanonical
register widths, valid-but-unmodelled main/compression/size/pitch/range
cases and preinit/old-profile stops. All positives/negatives check exact
return or stop, independent expected record state, selected VRAM and
context/FIFO memory probes, allocator quota and debug state.
Normal `make test-gcm-tile-info` runs owned 581 checks.
Optional `make test-public-static1-tile-info STATIC1_ELF=path` runs prior
actual profiles and requires independently verified STWX dependency
(core SHA4c91cfe727f352a5d4da55825c5e1fe736b52760869e212ce2fdd2d1845bb19d).

External pinned original input RPCS3/ps3autotests commit
b5cff063354cbfaa8027621f39561e4a2a1543dc, static1 ELF SHA256
1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c,
not bundled/modified. Natural first SetTileInfo at retired30399:
index0/location0/offset0/size0x780000/pitch0x1400/comp0/base0/bank0.
Returns zero after30400 with exact unbound record. Then actual
`cellGcmBindTile` NID0x4524cccd r3=0 at pc0x1ff0058 is explicitly
unsupported after30418 retired,83 imports,164 TTY bytes. Original context
GET=PUT0x1000, accepted publications0, FIFO bytes0, no renderer.
