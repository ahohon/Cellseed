# Experimental headless first flip (0.55)

This is an explicit opt-in public-homebrew experiment, not the default exact-only
profile, a hardware-accurate PS3 renderer, a host swapchain or a game frame.
The independent ideal-area smooth-polygon callback is uncalibrated against RSX.
The original pinned primitives ELF is not patched or distributed. The ordinary
exact-only profile still stops before scope 11 (GET 0x13e8, ten verified host
reference draws, no flip); the previous experimental prefix API still stops
after 14 draws at GET 0x1544, no flip.

## Observed ABI and transaction boundary

The separate experimental headless API requires the fourteen admitted
callbacks, and allocates its snapshot storage in advance. The original guest
naturally appended a FLIP id 0, reset flip status to WAITING, and published PUT
0x1554. After the fourteen draws, only the captured tail is admitted:
stipple disable at IO 0x1544 (header 0x0004147c, value 0) and one FLIP command
at IO 0x154c (header 0x0004feac, id 0). Registration, dimensions, offset, pitch,
backing, control, quality and append record are checked. Queueing commits
the legitimate tail state and GET/REF and records a snapshot descriptor and
quality; it does not mark DONE or latch a front image. The separate explicit
host latch checks that the pending descriptor, memory, process, quality and
control still agree, then copies the actual registered ARGB bytes into the
preallocated snapshot and marks DONE. Missing backing and invalid commands
refuse without partially committing a queue or front snapshot.

The public PSL1GHT rsx API and RPCS3 implementation document buffer registration,
flip preparation and status polling, including the old append-only call.
Relevant references, with inspected RPCS3 blob ids:

- [PSL1GHT rsx.h](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/rsx.h)
- [RPCS3 cellGcmSys.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp), 92fd2afc0827976a2d88f58daadee14d63a6cfd5
- [RPCS3 gcm_enums.h](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/RSX/gcm_enums.h), 311bc6a9ade662a12b25e947bef735544edefb30

In the immediate host-latch case the actual guest receives DONE at retired
22639, 45 imports. In the separate delayed case the actual guest first receives
WAITING at retired 22639, host explicitly latches, and the guest naturally
executes syscall 141 with 300 microseconds at retired 22661. Only the admitted
one-shot sleep is supported in this profile. It blocks until an explicit
virtual clock advance to the requested wake; an early advance leaves it blocked
and overshoot is denied. Then genuine execution resumes and observes DONE at
retired 22681, 46 imports. This is bounded virtual time, not measured physical
timing, vblank, IRQ behavior or host pacing.

- [PSL1GHT systime.h](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/sys/systime.h), adc5ba35228f06cb1cc84745e41a4dfe6f55f990
- [RPCS3 sys_timer.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_timer.cpp), e65fa104321b6db2e150b2ab3bbcad243749cad5

Natural continuation reaches a second publication at retired 22813, 50 imports:
PUT 0x1ab8, GET 0x1554, next actual method 0x324 value 0x01010101. The guest has
reset WAITING and appended a second command, but the one-shot profile refuses
the new publication. The existing front snapshot remains unchanged; no second
queue or latch is claimed.

## Evidence

Actual display buffer 0: 1280 × 720, pitch 5120, 182663 lit pixels. The
SHA-256 of latched raw guest ARGB is
6b33426b16d3ad8608bea8b7d1ee4c247a24343f10798225a7a7e2bd32f8d58e.
Actual guest Z24S8 SHA-256 separately:
e180dadb5aa773db9803fb46637aa45356a80844e862b662d4de0e20d80302cd.
All bytes agree with the independent cumulative host reference including its
uncalibrated ideal-area scope. The quality mask 0x400, verified prefix 10,
first uncalibrated ordinal 10 (IO 0x1408), and model designation accompany the
actual snapshot and survive latch. They cannot be treated as PS3-exact.

Normal make all/test and old exact-only / experimental no-flip regressions
passed. New optional target `make test-public-experimental-headless-flip`
uses the same pinned fixture and reference arguments as the 0.54 target.
Eleven scenarios check all actual A/Z, front, quality, status and prior
state: immediate and delayed genuine DONE, invalid id, missing backing,
wrong sleep, natural second publication refusal, queue-only, invalid id 8,
malformed header, changed stipple disable and changed display descriptor.
The sanitizer-focused target uses PREFIX_SANITIZER_SUBSET=1, covering the
first six scenarios, not the remaining five. No PS3 game, physical present,
IRQ, physical FPS or full physical RSX equivalence has been demonstrated.
