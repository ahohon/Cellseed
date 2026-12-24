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
