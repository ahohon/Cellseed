# Public static1 bounded metadata-state prefix (0.74)

A separate explicit host opt-in, `enable_static1_metadata_prefix(expected)`,
on top of the 0.73 capture-only validator. Unlike 0.73, it consumes only
the first 23 **state-write packets** of the genuine first attempted FIFO
publication from the pinned unchanged public static1 guest, committing an
independent metadata register record and advancing GET from 0x1000 to
0x1124. The next actual method is NV4097 CLEAR_SURFACE (byte method 0x1d94,
value 0xf1). It is refused, not executed. No render, clear, draw, shader
execution, tile/depth reinterpretation, physical memory write, flip or REF
effect is modelled. This is a state-only prefix, not an accepted complete
publication, and does not increment the complete-publication counter.
0.73 capture-only remains available and does not advance GET.

## Primary method evidence and bounded transaction

The actual state prefix contains 23 packets, 50 writes to 42 distinct
destination registers. The [public RPCS3 gcm_enums.h](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/gcm_enums.h)
(blob 311bc6a9ade662a12b25e947bef735544edefb30) identifies each base register
family in the capture as NV4097 state-setting methods:

- DMA color A/B/C/D and ZETA: 0x18c, 0x194, 0x198, 0x1b4, 0x1b8.
- Surface clip H/V, format, pitches, color/ZETA offsets, color target,
  window offset: 0x200–0x220, 0x22c, 0x280–0x28c, 0x2b8 (only explicitly
  admitted addresses).
- Blend enable, color mask/MRT mask and clip min/max: 0x310, 0x324, 0x370,
  0x394, 0x398.
- Scissor and viewport H/V; viewport offset and scale vectors:
  0x8c0/0x8c4, 0xa00/0xa04, 0xa20–0xa3c.
- Depth function and enable, shader window, Z/STENCIL and color clear
  **values** (not the clear command): 0xa6c, 0xa74, 0x1d88, 0x1d8c, 0x1d90.

The exact bounded method/payload whitelist and source windows are those
already independently verified in 0.73. The state consumer re-parses only
these state-setting packet words from that actual, complete admitted
observation, applying repeated writes to the same register record and
refusing any non-state method in the prefix. This does not install the
existing hardware/raster execution state. The earlier capture-only
depth-mode-9 exclusion remains in force. A changed packet or source,
including a changed later clear/draw sequence, fails the entire bounded
admission and leaves GET at 0x1000, with no partly committed metadata.

Only once every state write and the actual next clear packet has been
validated, and guest control/backing still agrees, the state-only
transaction commits the register record and the one GET update. No other
guest address is written by this inspection. The complete attempted batch
remains unaccepted: GET 0x1124, PUT 0x127c, REF 0xffffffff, complete
publications zero. The first actual clear packet is still at GET;
CLEAR_SURFACE is a write-producing operation on a depth tile whose
compressed semantics are unsupported. No false success or artificial
frame is returned.

## Independent validation

`make test-public-static1-metadata-prefix STATIC1_ELF=/path/to/original.elf`
uses the same pinned source and separate source oracle as 0.73.
The independent Python observer reconstructs all 42 register values,
repeated write counts, and the 23-packet/50-write boundary from the actual
SHA-256-pinned FIFO bytes. The C++ test observes the actual guest with the
new explicit profile, checks the GET/REF and first clear refusal, compares
all underlying backed color/depth sample-range words before and after the
transaction (without treating compressed tile data as linear pixels),
and verifies no raster profile or renderer exists. Nine test-instance
mutations cover blend, texture-coordinate control, malformed packet, VP,
FP, vertex source, draw count, attempted reference, and display descriptor.
The legacy no-profile case and separate 0.73 capture-only target retain
their earlier refusal boundary.

The original external ELF and its shader code are not bundled. This
result is further state-machine compatibility for one authentic public
homebrew, not proof of physical PS3 rendering accuracy, frame delivery,
timing or commercial game support.
