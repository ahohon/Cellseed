# Raw LV2 RSX IO map and bounded real command consumption (0.25)

`--lv2-rsx-mapped-fifo` is a new isolated opt-in profile, extending the
raw device/local-memory and idle-context models from 0.23/0.24. It
provides actual backed mappings and a bounded command consumer, not a
default GCM initializer or rendering backend. The old
`--lv2-rsx-idle-context` still rejects raw map and FIFO publication.
Ordinary LV2 and `_cellGcmInitBody` stay unchanged.

## IO resource map

Raw 672 takes a live context id, IO offset, guest EA, size, flags. Raw
673 takes context id, IO offset and size. The implemented model:

- 1 MiB-aligned IO/EA/size, size nonzero, no overflow, a bounded 256 MiB
  default IO aperture; all requested pages verified before any change.
- Only whole, live 1 MiB user-heap allocations can back the map. The
  4 MiB model heap deliberately distinguishes 1 MiB-page allocations
  from merely aligned 64 KiB-page allocations. Static image, MMIO,
  VRAM, stack, unmapped ranges and other system-mode apertures are
  not admitted. No external process memory can be mapped.
- A forward table translates 256 IO pages; a reverse table protects
  the four possible physical guest heap pages. New disjoint mappings
  and identical remaps are supported; conflicting IO or EA associations
  stop explicitly, instead of guessing the hardware alias/replacement
  policy. Optional flags are not implemented.
- Unmap can remove one or multiple pages (including holes), clearing
  both associations. Reuse an IO offset safely after unmapping.
  A mapped page pins its entire guest allocation; premature raw 349
  stops with model-limit, direct memory release refuses it. No allocator
  accounting changes due to mapping. Context free or process exit clears
  every live association. Releasing context does not release the user
  allocations themselves, so the guest can free them afterward.
- The model reads each FIFO word directly from the current BE guest
  backing, not a staged copy or a host pointer, and supports differently
  ordered/noncontiguous EA pages mapped into consecutive IO offsets.

## Raw context control and real command effects

One form of raw 674, package 1 (FIFO reset), is supported only with
equal GET/PUT, a mapped aligned offset, and zero remaining arguments.
It sets the raw context's guest GET/PUT and model cursor, preserving
REF. There is no outstanding asynchronous FIFO operation to abort.

The producer writes command words to guest memory, then publishes
the IO offset in PUT (+0x40 in raw DMA control). The PPU sync instruction
is the previously implemented barrier in the sequential interpreter.
GET (+0x44) and REF (+0x48) are device-owned; writes are detected
immediately. Before reset, writing nonzero PUT is an explicit stop.

Only exact zero NOP and packet header 0x00040050 with one BE-u32
SET_REF parameter are accepted. Once PUT is published, the consumer
decodes every word of the new monotonic region, including parameters
crossing IO page boundaries. It changes GET, REF and counters only
after the entire region passes. A 64 KiB per-publication cap bounds
work. This transactional choice is deliberately stricter than actual
hardware packet-by-packet processing. A hole, reverse/unaligned/oversize
PUT, truncated/unknown packet, unsupported raw attribute or forged
GET/REF yields model-limit without a fake completion or partially
credited batch. Publication reaching the exact exclusive aperture end
is allowed provided its last word is valid.

No actual GPU draws, flips, timestamps, vblank or interrupts are
generated. No full GCM context, segment jump/callback, offset table,
render target, Vulkan device, or PS3 game execution is implied. Other
raw 674 attributes, notably display flip, stay explicit stops. The
profile still rejects nonzero guest sleeps: it has no interrupt
timing model.

## Source evidence

- [RPCS3 raw 672/673/674 parameter validation and IO table operations](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_rsx.cpp):
  1 MiB page granularity, nonzero bounded ranges, default main-memory
  aperture, higher EAs requiring 1 MiB backing, forward/reverse
  translations, removal of mappings, and package 1's GET/PUT reset.
  The source accepts additional cases (e.g. remapping a different EA);
  this bounded model explicitly does not claim them.
- [RPCS3 FIFO translation and cache boundaries](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/RSXFIFO.cpp):
  command reads through mapped IO addresses, empty FIFO when GET==PUT,
  distinct 1 MiB mapping boundaries, zero-count NOP, and method count
  bits 18–28.
- [PSL1GHT raw RSX methods](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h),
  [packet construction](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h),
  [flush/finish](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/buffer_impl.h)
  and [GCM public ABI](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/gcm_sys.h):
  SET_REF at method 0x0050, one-word parameter header and guest control
  registers. See also the existing [GCM user-FIFO profile](GCM-USER-FIFO.md).
  Public documents checked 2026-12-22; implementation independently
  written, no firmware/game/SDK files used.

## Reproduce

```sh
make -j4 all test-rsx-mapped-fifo test-rsx-idle-context test-rsx-resources
python3 tools/make_rsx_mapped_fifo_fixture.py build/rsx-mapped-fifo.elf
build/cellseed --lv2-rsx-mapped-fifo build/rsx-mapped-fifo.elf
```

The self-checking original PPC64 ELF builds two different guest pages,
maps them in reversed EA order into consecutive IO offsets, executes
the first SET_REF across the page boundary and a second SET_REF after
a NOP, reads exact GET and REF after each publication, unmaps and frees
all resources, and exits. Negative fixtures cover a mapping alias, an
unmapped parameter, a bad second batch (its valid prefix is not
credited), premature backing free and submission after unmap.
The previous idle context profile naturally stops on 672.
