# Public static1 diagnostic: bind tile metadata (isolated 0.69)

Optional `enable_gcm_bind_tile()` extends the explicit capture-only tile-info
profile with library-qualified cellGcmBindTile NID0x4524cccd, error_code(u8).
Primary witness: pinned RPCS3 commit 717274790b958e4383e6311b86243d21d65ba390,
[BindTile](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L340-L351).
The primary method checks index >=15 (INVALID_VALUE 0x80210003), otherwise
sets the corresponding bound bit. It does not check metadata overlap.
The bounded profile additionally requires canonical r3 width, initialized
main CPU and GCM context, pre-existing admitted descriptor and backing
range. Noncanonical, preinit, unset or missing backing are explicit
model-limit stops; no fake successful setup. Valid repeated bind is
idempotent on bound state, increments admission count, and returns zero.
An existing bound descriptor replacement keeps its bound bit as the
primary SetTileInfo assigns the record's fields separately.

This is bound-bit metadata only, not a physical tiling or compression
implementation. It does not create guest-visible packed tile records,
alter guest memory, FIFO state, or renderer. The separate getter, unbind
and compression interpretation are unsupported. Overlapping admitted
uncompressed records may be recorded and bound, as the primary API
does not reject overlap; no physical alias behavior or access/render
semantics are asserted. Old tile-info profile remains unhandled at BindTile.

Owned tests invoke actual real imports through guest ABI stubs: set/bind,
repeat bind, second overlapping record slot14 and bind, bound slot0
replacement, canonical invalid index15/255, noncanonical width256,
preinit/unset/unset-after-bind/old-profile stops. Each call checks exact
return or stop, independent full descriptor and bound state, all GPRs
except return, VRAM and context/FIFO probes, allocator quota and debug
state. 140 checks. Normal `make test-gcm-bind-tile` runs owned tests.

Original pinned external public static1 ELF SHA256
1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c,
RPCS3/ps3autotests commit b5cff063354cbfaa8027621f39561e4a2a1543dc,
not bundled or modified. Actual BindTile index0 at retired30417 succeeds
after30418 and retains exact local slot0 offset0 size0x780000 pitch0x1400
comp0/base0/bank0, now bound. Next actual SetTileInfo index1/local/offset
0x780000/size0x3c0000/pitch0x1400/comp9/base0/bank3 is explicitly refused
at retired30451,84 imports,164 TTY bytes. Primary comp9 names
CELL_GCM_COMPMODE_Z32_SEPSTENCIL; no compression semantics are inferred.
Existing uncompressed record remains bound and compressed slot1 absent.
Actual first-segment context unchanged, GET=PUT0x1000, FIFO bytes0,
accepted publications0. No renderer or frame/FPS claim.

Optional `make test-public-static1-bind-tile STATIC1_ELF=path` runs
all prior actual profiles plus two deterministic new traces. Requires
the previously verified STWX dependency (core SHA
4c91cfe727f352a5d4da55825c5e1fe736b52760869e212ce2fdd2d1845bb19d).
