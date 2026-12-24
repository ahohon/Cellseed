# Original indexed/font flip submission (pending only)

The original pinned open RSXTest naturally calls `gcmResetFlipStatus`
(cellGcmSys b2e761d4) and `gcmSetFlip` (dc09357e) after its committed
indexed/font second PUT. The existing opt-in SDK enqueue path accepts
only an owned registered display buffer and appends the actual command
without touching PUT, GET, labels, display status or timing.

The original then executes its actual third PUT (24 bytes, SHA-256
3b1d4308a142ae699fd0e7368b7234b0b655e92c7fa97b8593deb7de8ab3e26e):

```
00040a74 00000001 00040310 00000000 0004feac 00000000
```

This restores depth test and blending after the SDK font pass, followed by
the registered display buffer 0 flip command. The new separate explicit
single-use `enable_rsx_indexed_flip_submission` permits only that complete
owned transaction after a previously successful indexed/font/label
publication and the actual SDK append. It validates reference provenance,
registered display and committed surface identity, mapped FIFO/current/GET,
prior label, waiting/reset state, all six words and counters. Invalid or
truncated input, state mismatch, wrong ID, or later tail preserves the prior
committed state and actual GET. No partial prefix execution is allowed.

The accepted PUT commits only real depth/blend restores, GET and a logical
pending descriptor; it does not mark status DONE, emit a timing or vblank
signal, make a capture, present a host image, or claim display completion.
The original PPU then naturally stops at `gcmSetWaitFlip` (983fb9aa) with
5,212,284 retired/158 imports and GET=PUT=0x1d04. The gate-off observer
retains the FEAC refusal at IO0x1cfc. All source/attachment/label guards and
clock remain unchanged. The uncalibrated ideal render, reference-init and
dither flags remain explicit.

Public ABI/source: [pinned PSL1GHT GCM exports](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/libgcm_sys/exports.h)
and [pinned RSXTest utilities](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtest/source/rsxutil.cpp).
These establish source/API intent, not physical hardware timing.

After regenerating the checked open sample witnesses, run:

```sh
make test-public-psl1ght-rsxtest-original-pending-flip RSXTEST_ELF=/path/to/rsxtest.elf FONT_WITNESS_DIR=/path/to/witness INDEXED_FONT_EXPECTED_RGB=/path/to/ideal.rgb.bin
```

The separate mode `flip-gate-off` verifies the unchanged natural strict
refusal; `valid` verifies the authentic pending submission. Negative
replays are explicitly mutated controls, not original progress.

## Indexed SDK wait enqueue and the fourth original publication boundary

A separate pre-execution opt-in, `enable_gcm_indexed_wait_flip_enqueue`,
allows the original pending `gcmSetWaitFlip` void call. The immutable
pending descriptor, previous backend label and context owner, three
publications, committed display/surface identity, live PUT/GET/REF, prior
FEAC command, SDK cursor, callback and complete mapped 12-byte segment are
validated before any write. The existing public-reference wait command
encoding (see [XRGB wait enqueue](RSXTIMESTAMP-XRGB-WAIT-FLIP-ENQUEUE.md))
is appended as `00080064 00000010 00000000`; only CURRENT and these three
FIFO words change, never the argument registers, labels, flip state or clock.
Strict `valid` mode still stops at the unsupported wait import without this
new opt-in. The explicit `wait-*` mutations test wrong and high-bit context,
stale callback/cursor/GET/backend label/flip ID and segment bounds, with
unchanged guard memory, FIFO/control words, and pending descriptor on refusal.

The pinned original [rsxutil.cpp](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtest/source/rsxutil.cpp)
actually appends the wait, toggles its buffer, sets the next target and
returns to the draw loop before its next status poll. After the genuine
enqueue at 5,212,284 retired / 158 imports, the unchanged guest advances
40,967 instructions / 12 imports to its actual fourth PUT store (PC
0x1afb8, opcode 0x913f0000; 5,253,251 retired / 170 imports). The guest
writes PUT=0x2928; GET remains 0x1d04; CURRENT=0x20102928; REF=0xffffffff.
The authentic 777-word (3,108-byte) queued batch has SHA-256
`83dd0324b0d1340e28fa23213add6cf6bfa6d9f588b2b3442b7e6390fee04ee5`.
It starts with the wait acquire, then the owned buffer 1 surface (color
offset 0xf1f6f80, pitch 5120, 1280x720) and new draw state; its final
backend label release encodes value 2. The whole batch refuses while
buffer 0 remains pending and WAITING; no additional callbacks, no CPU
status query, no label update, no color/depth change, no completion,
second rendered frame, physical timing, or game progress is claimed.

Use the above test target with `RSXTEST_PENDING_FLIP_MODE=wait-valid` to
reproduce this authentic boundary and hash. Without the mode selector,
it runs the previous ten submission cases and the nine new wait cases.
