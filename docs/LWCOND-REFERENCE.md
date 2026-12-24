# Owned lightweight condition variable reference

Explicit opt-in `enable_lwcond_reference()` before guest execution selects a
single-main, finite-timeout reference model. It is not a SPURS implementation
or a multi-PPU scheduler and it cannot be enabled together with the thread-pair
profile. Default imports remain unsupported.

ABI: pinned open [PSL1GHT `lv2/cond.h`](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/lv2/cond.h)
and [liblv2 FNIDs](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/liblv2/exports.h)
define create (`da0eb71a`), destroy (`1c9a942c`), signal (`ef87a695`),
signal-all (`e9a1bd84`), wait (`2a6d9d51`). The API documents atomic release
and reacquisition when waiting. Independent public reference correspondence
at [RPCS3 127867be `sys_lwcond_.cpp`](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/Modules/sys_lwcond_.cpp)
and [`sys_lwmutex.h`](https://github.com/RPCS3/rpcs3/blob/127867be7ace3eb40b2bdc0ac0b2e75bfedce18b/rpcs3/Emu/Cell/lv2/sys_lwmutex.h)
is used as behavioral corroboration, not transplanted implementation or
physical hardware evidence. The two words of the compact 32-bit pointer ABI
are the associated mutex address and queue id. Destruction preserves the
associated pointer and writes the retired queue marker `fffffffe`. IDs in
this implementation are opaque process-local monotonic model tokens.

Creation requires a stable writable image or main-stack control and an
existing owned, compatible live lightweight mutex; both control records and
backing are revalidated on each operation. Associated mutex destruction and
overlapping object creation refuse without mutation. Heap/device/transient
mapping controls, multiple PPU contexts, signal-to, unbounded waits, active
RSX/SPU contexts and unknown/forged IDs are not admitted. No widening of
ordinary HLE data permissions is made. Empty signal/signal-all do not latch
an event or modify guest memory. A finite wait by the sole owner drops the
lock and recursive depth before returning a timer-wait stop. Only explicit
virtual clock advancement permits reacquisition. At the deadline the same
CPU/address space, PC, arguments, condition association, mutex identity and
still-free mutex must all validate; ownership and prior recursive depth are
restored and the result is `CELL_ETIMEDOUT`. A corrupted wake stops rather
than inventing an owner or successful signal. There is deliberately no path
that returns success from condition wait and no physical timing claim.

`make test-lwcond-reference` generates an independently authored plaintext
ELF and executes real PPU instructions through its imported entrypoints. The
guest reached an actual wait (166 retired PPU instructions), released its
recursive lock, remained blocked before clock 50, reacquired depth one only
at the injected deadline returning ETIMEDOUT, and completed another 110
instructions / total eleven imports with guest exit status zero. Separate
controls cover duplicate/malformed objects, association/ID corruption,
unsupported pointers/lifetimes, bounded capacity, owner checks, empty signals,
strict disabled profile, foreign wake and mutated suspended controls. These
are not claims of PS3 hardware conformance, original SPURS startup or a game.
