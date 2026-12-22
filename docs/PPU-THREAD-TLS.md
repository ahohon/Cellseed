# Isolated compact TLS + 4 KiB worker stack proof

This extends the separate 0.44 owned-fixture pair, not production
Lv2Process. Existing compact loader validates an actual PT_TLS inside its
readable PT_LOAD (8 initialized bytes, 16 total). Before main execution
the proof copies the pristine template, zeros BSS and the 0x30-byte
system area; r13 points to TLS data +0x7000. On successful create, it
atomically allocates a separate guarded 4 KiB NX worker stack and bounded
worker TLS mapping, copies the pristine template rather than main's
mutated TLS, sets worker r13 independently. Worker stack and TLS are
data-only high guest ranges with unmapped guards, distinct from the main
stack and user heap quota. The optional allocator commits neither if
allocation fails; reallocation is zeroed and requires prior release.
No full OS TCB is claimed: the system area is zeroed, following the
open ABI implementation's observed incomplete system-area behavior.
Actual CRT TLS initialization, mutex setup, atexit and general TCB
semantics are still outside this proof.

Independent sources: [RPCS3 TLS allocator and create wrapper](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_ppu_thread_.cpp)
(clear 0x30 system area, copy TLS file, zero tail, biased r13),
[PS3 thread stack rounding and entry pair](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_ppu_thread.cpp),
[PSL1GHT public thread API](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/sys/thread.h).
No copied implementation. The fixture initializes TLS prior to guest
entry and has no PRX TLS initialization call; actual original's main
TLS import is still governed by the unchanged production model.

Owned pair normal: thread create actual NID import with compact entry
descriptor, 4096 stack and joinable flag; main changes initialized word
0x1234→0x1111 and BSS0→0x3333, worker observes original 0x1234/BSS0,
changes its own to0x2222/0x4444, writes shared memory and executes raw41.
Main actually blocks in raw44; result 0x47 only after worker exit,
then both worker stack and TLS are unmapped. Parent TLS is unchanged.
Total120 retired (main67, worker53); sliced runs identical. At budget80
or worker fault join output remains untouched. Rejected create does not
allocate or write ID; malformed PT_TLS rejected. Worker memory unit checks
guard crossing, NX, initialization, duplicate allocation rollback,
unmap, reallocation and unchanged heap quota/main stack.

`make test-ppu-thread-tls test-ppu-thread-pair`.
Original public event flag ELF remains unchanged: 1863/2790 exact bytes,
NID 0x24a1ea07 after 175295; no authentic thread created. Next precise gate:
replace single-main-only Lv2Process global terminal/wait and identity with
per-thread state, bounded scheduler with admitted workers/priority and
private event wait queues, ownership-aware locks, real PRX TLS allocator
initialization/exit teardown. No fake production thread-create success.
