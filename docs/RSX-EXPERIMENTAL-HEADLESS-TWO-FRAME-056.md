# Experimental two-buffer headless sequence (0.56)

Separate opt-in, bounded to two frames of the pinned, unchanged public
primitives homebrew. No change to the default exact-only ten-draw stop,
the no-flip experimental prefix, or the previous one-shot headless API and
its second-publication refusal. The ideal-area polygon smooth scope remains
uncalibrated against physical RSX; neither buffer is PS3-exact.

## Actual publication and synchronization

The original guest naturally publishes a second batch following the first
actual headless latch and genuine guest DONE. The captured second FIFO
[0x1554,0x1ab8) SHA-256 is
3783e17dec8bbb0242e3520e6c8427063d3c510be73f427bfd775975250e8f4e.
Compared packet-by-packet with the first published FIFO [0x1000,0x1554),
the actual second batch adds the NV406E semaphore offset and acquire
packets (IO 0x16cc and 0x16d4, offset 0x10 and expected word 0),
changes the surface A offset from 0 to 0x384000, and changes FLIP id from
0 to 1. The depth offset is unchanged at 0x708000. Actual vertex,
fragment program, transform, raster, clear and fourteen ordered draw
commands are consumed through the existing bounded validator and private
render callbacks; no skipping or fabricated rendering. The second buffer is
admitted only through the explicit two-frame API and exact captured scope
bounds. Persisted primitive state is explicitly validated (disabled polygon
smooth/stipple and BACK FILL carried over from prior commands), not erased
to mimic first-frame unset register values.

The public RSX reference identifies byte methods 0x64/0x68 as semaphore
offset/acquire, and the wait-flip command sequence targets label offset
0x10 with expected value zero. Relevant inspected sources:

- [RPCS3 gcm_enums.h](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/gcm_enums.h), blob 311bc6a9ade662a12b25e947bef735544edefb30.
- [RPCS3 cellGcmSys.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp), blob 92fd2afc0827976a2d88f58daadee14d63a6cfd5, wait-flip export.
- [RPCS3 rsx_methods.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/rsx_methods.cpp), blob c0a9643f4e706b220029c892bb10c629e292f45d, flip clears 16 bytes at label base + 0x10.
- [RPCS3 sys_rsx.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_rsx.cpp), blob 7aaa54d6433eab28c9f6a66ef2db88393b0822d4, label base maps to reports area and physical reference comment corroborates the 16-byte reset.
- [PSL1GHT rsx.h](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/rsx.h), public SDK describes alternating registered color buffers and wait-flip usage.

The first headless latch in this two-frame profile validates report backing
and actually releases all sixteen label bytes, not on queue submission.
The second first-draw transaction requires the precisely located offset and
acquire packets, checks the real guest report word against expected zero,
both registered buffer descriptors and the actual staged clear of the new
color/depth attachments. A nonzero word or invalid offset/value refuses the
whole transaction, without advancing GET, modifying A1/Z, resetting quality
or pretending a wake. No general asynchronous semaphore or IRQ model is
added. The second explicit latch independently releases the label and
copies actual buffer 1. First-latch storage is preallocated; the separate
second snapshot reserve guarantees the old front cannot be overwritten by
rendering to A1 or queueing FLIP id1.

## Evidence and bounds

Actual guest sequence with explicit host actions: first queue retired 18581;
WAITING at 22639, host latch buffer 0, actual syscall 141 300 us at 22661,
explicit virtual clock advance, DONE retired 22681; second queue retired
22820, GET/PUT 0x1ab8; explicit buffer 1 latch; second guest DONE retired
26878, 52 imports, 28 committed draws and 30 FIFO transactions. Both
registered 1280 × 720 color buffers individually match the independent
cumulative host oracle (182663 lit pixels each). The scene genuinely
repeats; identical pixels do not mean the second latch was a copy of the
first. A0 and A1 are disjoint actual guest attachments; A0 remains unchanged
while A1 is rendered, and the first latched descriptor/quality are retained
until the authentic second queue is latched. Z is the shared actual depth
surface and matches the independent per-scope depth oracle.

Each surface carries its own ordinal array, verified host-reference prefix
10 and uncalibrated mask 0x400 after smooth scope 11. The second first
uncalibrated BEGIN is IO 0x196c. It is not a promotion of the first surface's
quality; the first surface quality is retained while second rendering
progresses. Failed second rendering cannot replace the first front or its
quality. Actual third publication PUT 0x201c stops at GET 0x1ab8, method
0x324, value 0x01010101, retired 27010/56 imports. Third append/reset are
genuine guest actions; no third draw, queue, latch or DONE is modelled.

The optional target `make test-public-experimental-two-frame` uses the
same SHA-pinned arguments and independent reference bytes as 0.55.
It compares complete guest A0/A1/Z, retained front and per-surface quality,
actual FIFO boundaries, label release/acquire, both genuine guest DONE
observations and third-publication refusal. Additional controls mutate
only test-instance state: offset, acquire value, pending label word, buffer
descriptor, second smooth callback refusal after staging, wrong second
flip id, and missing control backing before second latch. Focused sanitizer
subset covers actual two-frame/third refusal, nonzero label and second smooth
callback refusal. Other negative tests are normal-build-only.

No physical PS3 fidelity, vblank, IRQ, host swapchain presentation,
commercial game launch, physical frame cadence, FPS or full process exit
is demonstrated. The first virtual poll uses 300 microseconds as a
bounded guest timer model, not as a physical timing measurement.
