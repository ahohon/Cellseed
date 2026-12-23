# Real initial GCM model state from the owned mapper-backed IO window

This explicitly selected profile admits RSX IO over fully aligned, live,
private second-mapper backing, without increasing its physical user quota or
granting ordinary HLE buffer, host pointer, instruction-fetch, or cross-Memory
DMA permission. Distinct checked reverse slot namespaces prevent mapper EAs
from being interpreted as unsigned heap indexes. Whole-range forward/reverse
validation precedes map/unmap mutation; disjoint heap and mapper routes
coexist, aliases/conflicts refuse, and release invalidates the second
object's mappings before removing its backing.

The existing bounded first-segment GCM model uses an explicit modern local
VRAM capacity choice (249 MiB) independent of actual firmware SDK. This
sample's PRX producer hint is zero; it is **not** evidence of physical
firmware or VRAM size. No host GPU access, real IRQ/vblank/interrupt thread,
segment rollover, flip, presentation or game success is implied.

Primary pinned PSL1GHT:
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/rsx/gcm_sys.h
  four context pointers, three control u32s, initial REF=0xffffffff.
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librsx/init.c
  rsxInit calls gcmInitBody then initializes local heap.
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/librsx/mm.c
  actual configuration query and heap sizing.
Independent reference:
- https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L419-L507
  IO0 mapping, 32KiB first fragment, begin/current=IO+4096, end=IO+32764,
  callback, context and control pointer, FIFO reset 0x1000.
- https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp#L1054-L1080
  aligned forward/reverse EA/IO table checks.

The unchanged pinned plaintext open rsxtimestamp ELF (separately supplied;
SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4)
naturally initializes the first GCM segment at retired 12,247:
guest output 0x10011190 receives context 0x60000000; begin/current 0x20101000,
end 0x20107ffc, callback OPD 0x1ff1440 (bounded rollover refusal), control
0x60100040 PUT/GET 0x1000 and REF 0xffffffff. IO=32MiB mapped at 0x20100000,
all 3072+512 table entries verified, backed local model=261095424 bytes.
It then executes actual configuration, video, local heap and display setup
imports, registering two 1280x720/5120-pitch display descriptors, not frames.
The next explicit unhandled boundary is gcmGetLabelAddress(255),
NID 0xf80196c1, PC0x1ff0158, retired 13,731 / 94 attempted imported calls.
No accepted FIFO publication, frame, game or real display output. This
checkpoint verifies guest memory/control data, not visual output.

Direct checks include both independent reverse namespaces, map aliases,
transactional conflicts, mixed unmap, stale-map invalidation, disabled route,
invalid extent/command/owner/output and valid non-observed 1MiB initial GCM
IO window. Run `make test-public-psl1ght-rsxtimestamp-gcm-mmapper PSL1GHT_ELF=/path/to/rsxtimestamp.elf`.
The previous `--second-map` profile still stops before GCM init.
