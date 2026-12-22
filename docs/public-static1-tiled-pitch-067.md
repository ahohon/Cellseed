# Public static1 diagnostic: tiled pitch query (isolated 0.67)
This optional capture-only continuation adds the real library-qualified
`cellGcmGetTiledPitchSize` NID 0x055bd74d, u32(u32), not a tile allocation,
binding, or renderer. The previously admitted explicit GCM debug profile
is extended by `enable_gcm_tiled_pitch()`. Default CLI and old profiles do
not recognize this import. Main CPU/memory and initialized GCM context are
required; noncanonical 64-bit arguments are refused atomically in this
bounded profile. No state/counter/memory/FIFO changes except the usual
import bookkeeping and the returned canonical u32 in GPR3.

Primary witness: RPCS3 implementation pinned at commit
717274790b958e4383e6311b86243d21d65ba390,
[discrete table](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L61-L71) and
[pitch query](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L419-L429). For a positive u32 value at most
65536 the result is the least discrete supported pitch not smaller than
the argument. Zero and values above 65536 return zero, per that source.
No generic power-of-two or multiple-of-alignment rounding is used. This
is a bounded source-backed model, not an independent hardware claim.

The owned synthetic ELF invokes the actual qualified import for every
canonical integer 0..65536, four above-range values (65537,65538,
0x7fffffff,0xffffffff), plus atomic noncanonical, preinitialization
and old-profile failures. Its separately generated interval oracle uses
the published hex range endpoints, not the production binary search.
Every success checks all GPRs except the exact returned GPR3, existing
debug state, context/FIFO sentinels, PUT/GET, allocator quota and FIFO
publication count. Negative failures check untouched GPRs and memory
snapshots. 196650 release checks passed.

External input: RPCS3/ps3autotests commit
b5cff063354cbfaa8027621f39561e4a2a1543dc,
`tests/rsx/rsx_fp_static/rsx_fp_static_test1.ppu.elf` SHA256
1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c,
not bundled or modified. Guest queries 0x1400 three times at retired
4068,4179,4200, returning exactly 0x1400 at 4069,4180,4201.
The original 0.66 baseline with STWX absent then stops at opcode
0x7d69012e pc=0x11280 retired30346 imports81. Independent verified
STWX core-only dependency SHA256
4c91cfe727f352a5d4da55825c5e1fe736b52760869e212ce2fdd2d1845bb19d
is not part of this pitch patch. With that dependency, original static1
stops on cellGcmSetTileInfo (NID 0xbd100dbc) at pc0x1ff0138 after
30400 retired,82 imports,164 TTY bytes. Actual r3/r4/r5/r6=0/0/0/0x780000.
There is no implementation of tile setup in this patch.
Actual GCM first-segment context remains at begin=current 0x30101000,
PUT=GET0x1000, accepted publications0, FIFO bytes0. No renderer invoked,
no frame or gaming performance claim.

`make test-gcm-tiled-pitch` runs owned tests.
`make test-public-static1-tiled-pitch STATIC1_ELF=/path/to/pinned.elf`
runs prior actual profiles plus two deterministic new traces and explicitly
distinguishes STWX dependency absent/present. Default stays unchanged.
