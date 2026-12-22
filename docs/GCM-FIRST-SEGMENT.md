# GCM first segment: opt-in imported homebrew resource profile (0.26)

`--lv2-cell-page-gcm-first-segment` is an experimental compatibility profile
for plaintext compact CELL_LV2 ELFs, distinct from normal firmware behavior.
Only the initial default command segment and synchronous resource queries
are admitted. The standard `--lv2-cell-page` and every earlier profile keep
the explicit unsupported `_cellGcmInitBody` stop. This is not a complete
GCM initialization, not a graphics backend, and not a game boot.

## What is actually initialized

The `cellGcmSys:0x15bae46b` import accepts the four guest ABI arguments.
The producer SDK in the validated PRX parameters must be at least
0x00250000; this selects Cellseed's modern reference model, not an
inference about the console's running firmware. The IO range is entirely
readable/writable, backed by actual live 1 MiB heap pages, aligned,
contained and large enough for the provided command size. Command size
is at least 32 KiB and a multiple of that size. The output is a checked
BE-u32 pointer cell outside the backing IO window. All inputs and the
spare import-arena slot are checked before allocations. Repeated init,
older SDK, other memory modes or invalid ranges remain explicit stops.

A successful *bounded* profile initialization allocates:

- a backed 249 MiB guest local memory region at 0xc0000000 (the chosen
  model size for a modern SDK), a 1 MiB device data aperture, and the
  actual 3 MiB context/control/driver/report areas and empty local event
  resource from 0.24;
- one bidirectional, pinned IO mapping at offset 0 into the supplied
  guest allocation, using the actual 0.25 mapper, plus initialized
  guest BE-u16 tables (3072 EA→IO and 512 IO→EA, 0xffff for unmapped).
  The table backing is located at a chosen data-aperture offset, not
  asserted to match firmware addresses; no public query exposes it yet;
- a raw FIFO reset to GET=PUT=0x1000 and default GCM REF=0xffffffff;
  the four-word guest command context at the device aperture points to
  IO+0x1000 (begin/current), IO+0x7ffc (end, reserved jump word), and
  an actual compact function descriptor in the already-reserved import
  arena. That descriptor traps with a specific model-limit if called for
  segment rollover, rather than pretending a callback executed.

Caller output is committed only after all resource allocation and init
has succeeded. Failure cleans up newly created backing and leaves
the caller pointer intact. Return r3=0 applies to this **opt-in initial
segment only**, not a claim that the firmware's full init completed.
No interrupt thread has been started; no asynchronous events, vblank,
display configuration, render target, or host GPU resource exists.
Those require additional emulation and are not given fake success.

The prior mapped FIFO consumer accepts real NOP and SET_REF words in
this segment only. The guest must advance CURRENT before publishing PUT.
The first segment's begin/end/callback and device-owned GET/REF are
checked, as are alleged out-of-segment writes and callback descriptor
tampering. Commands beyond the segment, unknown packets, malformed
submissions, flips and IRQ-dependent operations are explicit stops.
The raw 672–675 and 670/671 paths remain unavailable to guests in the
high-level profile so they cannot silently change its resources.
Memory beyond the first segment can be mapped but is not consumed
as commands by this model. No real segment switch has been implemented.

## Synchronous imports

- 0x21ac3697, cellGcmAddressToOffset: a live local-memory EA resolves
  to offset from the local base; a mapped main-memory EA resolves via
  the actual reverse IO map. Zero offset is valid. For unmapped EA,
  the documented GCM failure status 0x802100ff is returned, without
  changing the output. Malformed output pointers stop.
- 0xa547adde, cellGcmGetControlRegister: returns the existing guest raw
  DMA control address +0x40, not a new block or host pointer.
- 0xe315a0b2, cellGcmGetConfiguration: writes all six BE-u32 fields
  (local and IO EA, two sizes, memory/core reference-clock declarations)
  after validating the complete 24-byte output. The reference CELL_GCM
  export is void; this profile preserves r3. PSL1GHT's public declaration
  instead describes an integer result; no extra return status is invented.
  The clock declarations are model constants, not measured host clock
  rates. Query writes cannot alias the owned context/device/control
  data areas.
- These imports require an initialized first-segment profile. All other
  exports, including display buffers and flips, retain explicit stops.
  Raw control and queries are real backed data; nothing claims a frame.

## Evidence

- [PSL1GHT GCM public ABI and context/config/control layouts](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/rsx/gcm_sys.h)
  and [GCM NID table](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/sprx/libgcm_sys/exports.h).
- [RPCS3 CellGcm init, query and address-map behavior](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp)
  gives modern SDK sizing, resource dependencies, first segment limits,
  configuration fields, default mapping, GET/PUT reset, explicit callback
  and interrupt-thread creation, and local/main EA-to-offset conversion.
  [GCM error status](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellGcmSys.h).
- [RPCS3 raw RSX context lifecycle](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_rsx.cpp)
  plus the earlier independent Cellseed resource, context and IO profiles.
  Public sources checked on 2026-12-22; implementation independently
  written, no firmware, commercial game or emulator code copied.

## Reproduce

```sh
make -j4 all test-gcm-first-segment
make test-public-gcm-first-segment PRIMITIVES_ELF=/path/primitives.ppu.elf
```

The self-checking original PPC ELF and read-only observer check actual
context/VRAM/IO backing, all offset table entries, protected callback
descriptor, the three imports, and a real guest SET_REF publication.
Negative fixtures include old SDK, wrong heap page size, output alias,
bad size/output or config, duplicate and premature GCM calls, rollover
callback, malformed packets, current/segment overflow, and attempted
flip. A standard profile never silently gains GCM initialization.

### Immutable public graphics test

The external [ps3autotests primitives](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/primitives)
ELF SHA-256 ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b
is verified and not modified or bundled. The observer only reads memory
and registers after initial loader setup.

- Standard profile: natural stop at GCM init, 3917 instructions and
  23 imports; output at 0x30be0 remains 0.
- Experimental first-segment profile: reaches the same trap after
  3916 instructions, and then its actual guest sc returns r3=0 and
  stores 0x60000000 at 0x30be0. The guest continues through the normal
  return path; after 3955 total instructions and 24 imports it now
  stops on `cellSysutil:0x887572d5` (cellVideoOutGetState), PC 0x1ff0108.
  The backing context starts at EA 0x30101000 and ends at 0x30107ffc;
  raw control register address 0x60100040. No commands were published,
  no IRQ thread or video output was created, and no frame was drawn.

The next concrete blocker for this external graphics homebrew is
cellVideoOutGetState. A real rendered frame still needs supported
video/display configuration, graphics command decoding, shader/data
execution, and flip/interrupt lifecycle.
