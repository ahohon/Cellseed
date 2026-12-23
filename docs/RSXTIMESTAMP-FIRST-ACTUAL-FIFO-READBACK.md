# Authentic public rsxtimestamp first FIFO publication and explicit model readback

This is an isolated, opt-in startup/graphics diagnostic, not general commercial-game support. It retains the strict refusal path and does not synthesize a FIFO store, guest IRQ, vblank, DONE, present, run-loop completion or physical GPU timestamp. The original plaintext public ELF is externally supplied, unchanged, SHA-256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`. It is not bundled.

## Exact progression and negative controls

- `--gcm-label`: label query returns the owned guest address; the original CPU's initial STW sets label 255 zero. 13,787/96 stops at graphics handler registration.
- `--gcm-graphics`: validates original executable/descriptor/GOT anchor provenance, records registration, never invokes the callback. 19,715/108 stops at old padInfo. Public TTY and private log contain the same 119 bytes.
- `--pad-info`: fills 648 owned bytes of disconnected old padInfo. 21,887/109 stops at gcmSetFlip. Guest has constructed 55 actual FIFO words, independently matched against pinned SDK source formulas (220 bytes BE, SHA-256 `63c031603ab23282c3c6cdd4ba8793f1c87a17b6c8bc6f12472ec537094badc4`), not yet published.
- `--sdk-flip`: explicit SDK enqueue-only model appends 0x0004feac/0 without publishing. Authentic CPU PUT store at PC 0x11790 executes with 57 words BE228 bytes (SHA-256 `454a628699fed42ea74b2d8bb03506d0d9f7b4dcfeb3bc92dc2c777ab9c0dccd`). Strict parser rejects method 0x1800/QUERY_GET at IO 0x1000, PUT=0x10e4 / GET=0x1000, zero accepted publications.
- `--sdk-flip-xrgb-model`: explicit report/preserve-X model stages one full 921,600-pixel RGB/depth clear and refuses backend method 0x1d6c at IO 0x10cc, value 0xff0. 2,774,272 actual live frame/depth/other/report words checked unchanged; report, X taint and clear do not commit. Same CPU PUT/GET boundary.
- `--sdk-flip-backend-model`: separately enables owned backend label index 255; rejects final flip method 0xfeac at IO 0x10dc with parameter 0; same full transaction rollback, no label/report/clear commit or frame.
- `--sdk-flip-xrgb-readback`: the explicitly enabled, bounded single-batch model accepts the authentic original CPU publication, GET=PUT=0x10e4 REF=0xffffffff. It commits 921,600 pixels from actual XRGB surface 0x0f57afc0, pitch5120, 1280x720, with RGB `fe0100`, preserving raw X and committing depth `ffffff00`. Logical report ticks 1/3 are ordered around the clear, label255=1 is committed from actual encoded 0x00010000. No arbitrary label target. Host-only latch reads every RGB byte from committed guest backing and independently checks all prior untouched words. Observer halts at PC0x11794 immediately after the CPU store, 21,951 instructions/111 imports, one accepted publication. Guest status remains waiting; no later guest instruction, present, IRQ, physical GPU timings, DONE, or FPS. Raw X storage is **uncalibrated**, with sticky model taint; report ticks are logical ordinals, not physical measurements. The explicit RGB-only readback is not a calibrated physical frame or a new commercial-game result.

Independent Release replay: 6,944,453 checks; actual RGB SHA-256 `cbdb84cba8e1b4fdcf3d382ec9ed4f6c21455d8611aeb96aff741a80c13506d1`, XRGB BE backing SHA-256 `8d37636501dde0cc1de16b070ee2c560784a013d54181d0a38c787ecd0e32c4f`, depth SHA-256 `8002572d6659e5528725c4dc64dda170e4e026ea73b27fdb168545335f09ed4d`. No screenshot reconstruction or overlays. The guest's own log mentions intended 1800 frames; this is **not** a count of displayed frames.

## Commands (external public ELF required)

```
make -j2 test-public-psl1ght-rsxtimestamp-sdk-flip PSL1GHT_ELF=/absolute/path/rsxtimestamp.elf
make -j2 test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-model PSL1GHT_ELF=/absolute/path/rsxtimestamp.elf
make -j2 test-public-psl1ght-rsxtimestamp-sdk-flip-backend-model PSL1GHT_ELF=/absolute/path/rsxtimestamp.elf
make -j2 test-public-psl1ght-rsxtimestamp-sdk-flip-xrgb-readback PSL1GHT_ELF=/absolute/path/rsxtimestamp.elf
```

Optional explicit output prefix passed only to the headless observer (ensure all three output paths do not already exist): `build/psl1ght_initial_tls_lwmutex /absolute/path/rsxtimestamp.elf --sdk-flip-xrgb-readback /absolute/new/output-prefix`. The host observer emits `.rgb` (row-major RGB24, 2,764,800 bytes), `.xrgb-be` (actual guest 32-bit backing, 3,686,400 bytes) and `.z24s8` (depth backing, 3,686,400 bytes) after verified genuine publication and capture checks. RGB may be converted losslessly to PNG; no guest data is extracted from protected files. Source-only distributions include neither capture nor external input.

The later same-version sequential guest-buffer checkpoint retains this strict and first-readback proof; see [two-buffer model](RSXTIMESTAMP-XRGB-SEQUENTIAL-FRAMES.md).
