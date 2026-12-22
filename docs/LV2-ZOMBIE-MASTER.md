# Opt-in master exit with preserved joinable zombies
The new `--lv2-cell-page-thread-fifth-sibling-zombies FILE [budget]` profile extends the
callback-free imported thread exit profile. Previous profiles retain their exact admission,
join ownership and master-exit refusal boundaries.

RPCS3's primary [sys_ppu_thread.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_ppu_thread.cpp)
models a joinable exiting thread as a zombie until a real joiner arrives; the cleanup
releases its actual stack after join. Its real join is keyed by target thread ID, not
creator ownership. This bounded profile admits only the observed case: the master may exit
when every still-present child has **already actually exited** through the wrapper, has
released its TLS, retains its full zombie stack, and has no pending synchronization request.
Active children, raw-exited children with unreleased TLS, or invalid lifecycle state are
refused. The original guest master exit and its pending main join are validated before
mutating master TLS or any result. Child zombie IDs/stacks remain unchanged. After the
master's actual join, main may name an exact remaining orphaned zombie ID in a real join.
It may also genuinely request raw process exit after the master is reaped and all other
contexts are such zombies. Process teardown validates all remaining zombie mappings before
releasing any; it counts these releases separately from joins and thread exits. No arbitrary
peer join, detached worker, fresh ID reuse or general orphan adoption is admitted.

The owned actual guest fixtures test preservation of all five zombies after master join,
five target-ID joins in nontrivial order, actual process teardown, mixed join/teardown,
unknown/duplicate ID and foreign-output rejection, attempt before master exit, active
child refusal and raw-child refusal. Direct observer fault injection tests both invalid
saved main join and invalid last zombie stack before process teardown: no partial
publication, fabricated join or reap follows. Earlier profile master refusal remains explicit.

Pinned public `RPCS3/ps3autotests` event-flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled.
Actual 241811 retired instructions (213262 main, 27479 master, five siblings 214 each).
All six wrapper exits actually complete; main joins master once. All five child zombie
stack regions remain valid and their TLS regions remain unmapped, with no orphan joins
or process reaps. Exact 2535/2790 reference TTY bytes, 457 more than the wrapper-only profile.
The original naturally requests a detached create (caller main 1, arg 0, priority 1500,
stack 4096, flags 0, id_out 0xd0100d60, descriptor 0x20080, name pointer 0x1bfe0).
The profile refuses it. No fake create, join, process exit or zombie cleanup occurred.
