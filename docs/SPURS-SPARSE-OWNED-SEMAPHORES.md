# Sparse single-main owned semaphore prerequisites

`enable_sparse_owned_semaphores()` is explicit pre-entry opt-in, separate
from the existing bounded PPU thread-pair scheduler. It requires sparse
TLS/mapper setup and is incompatible with the thread-pair profile. Only
raw syscalls 90 (create), 91 (destroy), and 114 (get value) are admitted in
this scope; wait, trywait, post, IPC and cross-process scheduling remain
unhandled. No SPURS instance, worker or kernel is synthesized.

The pinned MIT PSL1GHT [syscall list](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/syscalls.h)
identifies these service numbers. The independent public RPCS3
[semaphore layout](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_semaphore.h)
and [service definitions](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_semaphore.cpp)
provide ABI evidence. No external implementation code is included.

The 32-byte big-endian private attribute resides in the active main PPU
stack frame. It specifies FIFO/priority protocol, process-private scope,
zero key/flags, and an eight-byte name. Signed initial/max values are
validated before publication. Output addresses must be four-byte aligned
and fully inside either the active owned stack frame or the process's
actual first mapped one-megabyte backing, with the recorded reservation,
physical object and size/alignment/flags all matching. No global memory
permission or allocator-suballocation claim is added. An output may not
alias its attribute. The bounded 32-slot registry stores independent
opaque monotonic IDs, values, maxima, protocols and names. Invalid numeric
values return the documented signed error; a stale/foreign ID returns
ESRCH. Unsupported pointer/IPC/capacity cases remain model-limit stops,
not fabricated hardware error codes. Create preflights every condition
before its four-byte result and registry/generation commit, and destroy
removes only the specified object. Both raw and imported process-exit
paths reap registered resources. No user-memory pages are charged for
these kernel-model objects.

`make test-public-psl1ght-spurs-sparse-owned-semaphores SPURS_ELF=...`
checks the pinned original plaintext ELF hash. The independently controlled
raw syscall harness runs the real public SPURS startup to its mapped
4096-byte allocation, then explicitly replays a genuine `sc` instruction
with independently authored semaphore arguments in a controlled frame.
This is not a new unmodified SPURS execution path. It creates 17 distinct
priority count-zero/max-one semaphores, independently reads each one,
destroys in a permuted order, and checks reuse with a fresh ID. For every
allocation ordinal 0..16, a genuine recoverable invalid-count error must
leave outputs and records exactly unchanged; the harness then destroys
all earlier successful objects and verifies the next successful ID.
Controlled tests cover 32-slot capacity refusal, stale IDs, return-valued
errors, invalid/aliased/unowned output and attribute, unknown IPC, gate-off,
unsupported waits/posts, raw/imported exit. Across supported individual
calls all 4096 mapped bytes, 64 attribute/guard bytes, clock, resource
quota and unaffected registers are checked; only the declared result
word can change. Untouched original gate-off/on independently still
refuses `spursInitializeWithAttribute` at 14,218 PPU / 61 imports, all
4,640 instance/attribute and guard bytes unchanged. No SPURS initialization,
semaphore wait/wake semantics, game launch or speed is claimed.

## Optional immediate count operations

The separate pre-entry `enable_sparse_owned_semaphore_count_ops()` requires
`enable_sparse_owned_semaphores()` and cannot be selected after TLS setup.
Raw 93 (trywait) and 94 (post) implement only the no-waiter count transition
from the pinned ABI/reference above. Acquiring one succeeds only when the
count is positive; zero returns `CELL_EBUSY`. Posting uses a signed 32-bit
count, rejects nonpositive counts with `CELL_EINVAL`, and refuses a sum above
maximum with `CELL_EBUSY`. A stale ID returns `CELL_ESRCH`; a non-32-bit ID
remains a model-limit refusal. Count and bound are checked before mutation;
subtraction of nonnegative existing count from maximum prevents signed
arithmetic overflow. All previous byte/range/CPU ownership checks remain.
Raw 92 (blocking wait), waiters, wakeup, IPC and cross-process scheduling
are still unsupported. The preceding metadata-only scope remains available
when the new gate is disabled. A controlled syscall test performs independent
try/acquire/release cycles on 17 actual private objects, maximum-count and
error boundary controls, with all unrelated state and mapped/stack bytes
unchanged. A separate original guest run with the new gate again refuses its
unchanged instance import; no original SPURS initialization or game claim.
