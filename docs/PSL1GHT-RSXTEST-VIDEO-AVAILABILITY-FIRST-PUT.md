# Original rsxtest: declared virtual availability and first actual PUT

The new explicit enable_virtual_video_availability() gate depends on
the existing virtual primary-video profile. It is an informational
query, not a physical monitor probe or mode change. The primary
[PSL1GHT public video header](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sysutil/video.h)
and named exports identify videoGetResolutionAvailability NID a322db75
with four u32 arguments (output, resolution ID, aspect, option).
Pinned [RPCS3 video implementation](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/Modules/cellVideoOut.cpp)
(blob 903df5ffd9c4587e54b0b4c899804983803c879c) returns a boolean based
on the selected virtual resolution and matching aspect (or AUTO);
secondary output returns unavailable. Its public
[enum header](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/Modules/cellVideoOut.h)
(blob c3529d195b3c4c244c279443eb43b49288c5ef7b) gives standard 2D
IDs 1,2,4,5,10,11,12,13 and primary/secondary/aspect definitions.

The bounded mode only accepts those standard 2D IDs, outputs 0/1,
aspect AUTO/4:3/16:9, and option zero. The primary output reports 1
only if ID matches the declared selected resolution and aspect
matches (or AUTO); other defined modes and secondary return 0.
Unknown, stereo, nonzero option, invalid enum or foreign process
remain explicit model stops. This is coherent with the existing
virtual metadata configuration, not a measured PS3 display. Only
the opt-in query counter changes; no guest output storage is used.

On unchanged pinned open rsxtest.elf (SHA
b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b),
the real guest requests primary 960x1080 (ID13) at retired 7296,
receives unavailable 0, then tries primary 720p (ID2) at retired
7339 and receives 1 for the already-declared virtual 720p mode.
It proceeds through actual GetResolution and Configure; persisted
virtual mode remains 720p pitch5120. No forced branch.

The actual first guest PUT store is PC 0x1afb8, opcode 0x913f0000,
retired 7673 / 59 imports. PUT=0x1030, GET=0x1000, REF=0xffffffff,
accepted publications=0. The independent capture of all 12 live
BE FIFO words, 48 bytes, SHA-256:
25447f5b3a13b8682529de9b25091c0f870a8e01895e64d0fe710fa96ac553d6.
Exact groups (header and argument pairs):

    00041d6c 00000ff0 00041d70 00010000
    00040064 00000ff0 00040068 00000001
    00041d6c 00000ff0 00041d70 00020000

The parser refuses the first method 0x1d6c, argument 0xff0, IO0x1000.
Actual label255 four words before/after attempted publication:
1337c0d3 1337babe 1337beef 1337f001. None changed.

## Primary next-packet evidence, not implementation

The original pinned [rsxtest rsxutil.cpp](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtest/source/rsxutil.cpp)
defines GCM_LABEL_INDEX=255 and initial value1. waitRSXIdle emits
backend release1, wait label1, then increments and calls waitFinish
which emits backend release2 and genuinely flushes PUT. All six
method/argument pairs are consistent with the named commands in
[PSL1GHT commands_impl.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librsx/commands_impl.h):
offset = 16*index, release swaps low byte and byte16, wait uses
NV406E semaphore offset and acquire as written. Pinned RPCS3
[NV4097 backend release](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/NV47/HW/nv4097.cpp)
(blob bef2e68db3c6df933b67713197281a4b34a79408) requires aligned
offset, the decoded release value and pipeline synchronization;
[NV406E acquire](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/RSX/NV47/HW/nv406e.cpp)
(blob 7cb11378a80dce4a46626360a8be5c6084090401) checks the real
label value and waits if unequal. This particular first FIFO
contains only synchronization, no draw/clear/texture packet. An
eventual bounded idle-pipeline transaction needs to preserve these
ordered effects and explicit refusal of unresolved waits or
workful pipelines. This checkpoint does not implement any release,
acquire, synchronization, label mutation or synthetic wake.

Run make test-public-psl1ght-rsxtest-video-availability
RSXTEST_ELF=/path/to/rsxtest.elf. The test verifies 96
defined query combinations across two explicit virtual mode
configurations, eight refusals including gate off and foreign
process, untouched guest storage, unchanged metadata except
query count, actual guest bounds and the exact FIFO capture.
No accepted publication, render, physical timing, game or FPS.

The later same-version [idle-only barrier](PSL1GHT-RSXTEST-IDLE-BARRIER.md), [bounded FMADD](PPU-FMADD.md), and [untouched SPURS instance observer](SPURS-INSTANCE-BARRIER.md) are separately bounded regressions, not physical frames or SPURS instance support.
