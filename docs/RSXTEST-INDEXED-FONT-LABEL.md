# Original RSXTest indexed/font completion publication
The bounded optional profile `enable_rsx_indexed_backend_label_model` is
independent from startup idle and display flip. It requires the caller-owned
slot distinct from the initial idle slot and reserved flip semaphore (1),
the reference-init/ideal-RNE model and the separate font renderer.
The unchanged open RSXTest after font rendering actually publishes the
terminal SDK invalidate sequence and backend label. The pinned PSL1GHT
280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca
`ppu/librsx/commands_impl.h` (SHA-256
30200691aff3fede2960b3eea0b69c517b9354a1ae29b1e097466b44add735a2)
defines the four cache invalidates with zero values (971–982) and
the backend label index/address and byte swap (63–74).
The same pinned `samples/graphics/debugfont_renderer/source/rsxdebugfontrenderer.cpp`
(SHA-256 e89a645d592b5622f2e1f8b0cf52585ab640ca88d7cfc86becab13531893d683)
issues the ordered draw, invalidate, backend label and flush at 150–166;
depth and blend restoration follow in printEnd. The reference source
documents commands, not physical GPU timing.
The final four invalidates increment logical metadata only; no physical
cache simulation is claimed. The exact terminal label pair is validated
in the actual FIFO and committed only after all three private draw callbacks
and literal writes succeed. A malformed tail, missing ownership or backend
refusal never publishes a partial draw, label, GET, or staged metadata.
The original reference-init and dither uncertainty stays sticky. The output
is an actual guest-backed RGB/Z buffer under an explicitly uncalibrated
mathematical model, not a physical GPU frame, flip completion or a game.

## Proven original boundary
The pinned original ELF (SHA-256
b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b)
naturally publishes its complete second FIFO from GET 0x1030 to PUT 0x1cec
(815 words, 226 packets). The terminal invalidates at 0x1cbc through 0x1cd8
precede the actual slot254 release (0x1cdc/0x1ce4, encoded 0x00010000).
The successful guest run commits exactly label254 0 to 1 after
4096 indexed triangles, 116954 geometry FP evaluations, and 4 font QUADS
(288 covered, 87 changed). Every one of 921600 color/depth pixels is
checked against the independent ideal scene, including the independent
font Fraction oracle. Raw X, guards, all other label words and all
input spans other than validated FP literals are preserved. The next
natural PPU stop is gcmSetFlip (cellGcmSys 0xdc09357e); the separate
enqueue profile is intentionally not enabled in this test. No physical
scanout, status completion or flip signal is produced.

After regenerating the pinned shader/font/raster witnesses, run:
`make test-public-psl1ght-rsxtest-original-second-put
RSXTEST_ELF=<pinned-ELF> FONT_WITNESS_DIR=<witness-dir>
INDEXED_FONT_EXPECTED_RGB=<independent-font-model.rgb.bin>`.
A separate negative replay may be selected with `RSXTEST_SECOND_PUT_MODE`;
only the successful unchanged original run is called original progression.
