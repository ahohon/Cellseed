# Experimental owned guest, two indexed logical completion epochs

This independent, optional **witness-dependent** regression does not use or modify
an original or rebuilt guest executable. The PPU code, ELF metadata, PRX stubs,
allocation calls, copies, synchronization, PUT stores and import calls are
newly authored by `tools/make_owned_indexed_two_epoch_fixture.py`. The fixture
requires already pinned public open shader, geometry, texture, font and FIFO
input witnesses; none are bundled. Expected RGB and Z24S8 are read only by the
host test, never installed in guest memory or supplied to the renderer. This
is not self-contained default QA, a new frame path, physical completion,
actual scanout, measured FPS, or commercial game execution.

## Provenance and actual guest initialization

The archived witness inputs come from public MIT [PSL1GHT revision
280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca](https://github.com/ps3dev/PSL1GHT/tree/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca).
The [debugfont renderer initializer](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/debugfont_renderer/source/rsxdebugfontrenderer.cpp#L65-L72),
[initial value](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/debugfont_renderer/source/rsxdebugfontrenderer.cpp#L27)
and [owned label ID](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/debugfont_renderer/include/rsxdebugfontrenderer.h#L62)
show why guest code initializes its own backend label 254 to zero. The authored
fixture performs a real `gcmGetLabelAddress(254)` and a guest STW; the omission
control leaves the fresh context's nonzero marker in that slot. No core guard
is relaxed to make the omitted initialization pass. The actual first idle
barrier, allocation and mapping, two display buffer registrations, five PUT
stores, two label-release epochs, two SDK flip and two SDK wait imports are
executed in the bounded emulator. The first and second queued draw inputs use
the exact existing 815- and 777-word public witnesses (the first wait's three
words are produced by the actual wait import; only the 774-word suffix of the
second draw is copied). The optional host callback invokes the existing pure
indexed and font reference evaluators on the actual validated private snapshots.

The first logical event releases the real comparison slot. The second explicitly
selected event observes that slot already equal to zero; it makes no new memory
write and does not infer a third acquire, reset the slot, inject an IRQ, render
again, advance virtual clock, or display anything. A0 and A1 are backed ideal
model attachments, not two physical frames. No claim concerns God of War III.

## Reproduction (opt-in only)

This explicitly selected experimental target uses the separately gated second
logical completion model included in the source. The strict original verifier
and ordinary release/CI targets remain unchanged. Provide directory A containing all
13 named exact inputs listed in the generator (`INPUTS`, `FIRST`, `SECOND`),
including the unmodified public `actual-second-fifo.bin` and
`actual-fourth-fifo.bin`. Provide directory B containing eight independent
reference files named and pinned by the C++ test: `sphere-fp.bin`, `donut-fp.bin`,
`frame2-sphere-fp.bin`, `frame2-donut-fp.bin`, `ideal.rgb.bin`,
`separate.depth.bin`, `frame2.rgb.bin`, `frame2.depth.bin`. The prior verified
witness artifacts provide these files and their provenance; do not substitute
unmatched rebuilds. The generator verifies each exact input SHA before writing
an ELF, and the harness verifies exact generated ELF and all reference SHA-256
values before executing. No external binaries are fetched or distributed.

On Linux with the same C++20 and GMP dependency as existing optional pure
renderer diagnostics:

```
make test-owned-indexed-two-epoch OWNED_INDEXED_WITNESS_DIR=/path/to/A OWNED_INDEXED_REF_DIR=/path/to/B
```

This produces the two diagnostic generated guests in the build directory only,
then runs separate fresh instances for valid, gate-off and omitted initialization.
The valid and gate-off fixture SHA256 is
`db40c6dd937efad83c2a8e2c51abd2bc0f4849fca59d7a332ed69d2fc29c9d9b`;
the omission fixture SHA256 is
`8c69a4c24b6b5c2bf244334ae05614069e572e57fb0df6a87a7e175384cbf4ef`.
The two generated guest files themselves contain public witness bytes and are
not included in source packages or this experimental proof distribution.

## Verified Linux release observations

Valid: 380,816 retired PPU instructions and 16 genuine import calls, five
publications (final GET=PUT `0x2940`), four indexed and two font callbacks.
Both ideal 1280×720 RGB/depth outputs match the pinned independent references
for all 921,600 pixels per buffer, and first A0 remains byte-identical across
the second draw. Backend label254 progressed 0→1→2. The first and explicitly
selected second logical events are accepted, wrong ID and duplicate refused.
Full guarded A0/A1/Z spans, the entire label bank, mapped FIFO, DMA controls,
context descriptor, CPU registers, clock, historical first completion/acquire
and pending second submission are unchanged by the second event. 6,683 harness
assertions passed (the exact byte comparisons include millions of attachment
bytes; not counted as individual harness assertions). No sixth PUT executed.

Gate-off: same 380,816 / 16 / 5 PUTs / 4+2 callbacks and both RGB/depth outputs;
second event refused atomically, 5,044 assertions PASS. Omission: 380,789 / 15 /
5 / 4+2, first label-release `0x1337c0d3`→1 rather than 0→1, second 1→2, both
RGB/depth outputs still exact; the strict second event refuses the wrong prior
label history atomically, 5,046 assertions PASS. These are isolated opt-in
reference-model tests, not default behavior or a game launch. All three modes also pass under Linux ASan/UBSan (`-O1 -g1`, `-fsanitize=address,undefined`, non-PIE, halt on error; leak detection disabled). Native Windows execution of this optional witness-dependent fixture is not verified.
