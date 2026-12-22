# Opt-in callback-free guest PPU thread exit wrapper
The new `--lv2-cell-page-thread-fifth-sibling-exit FILE [budget]` profile builds on the bounded
seven-context scheduler. Earlier launch profiles do not admit this import. It recognizes
only the observed user-mode import `sysPrxForUser:0xaff080a4` (sys_ppu_thread_exit, 64-bit value).
The raw syscall 41 remains separate.

Primary references: RPCS3's
[sys_ppu_thread_.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_ppu_thread_.cpp)
describes the wrapper's thread atexit callbacks, TLS release and raw exit;
[sys_ppu_thread.cpp](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_ppu_thread.cpp)
describes joinable zombie state, actual joiner publication and stack cleanup. NID was independently
checked via the documented name hash against the actual import.

The implemented subset admits no thread atexit registration imports. It handles a real admitted
child with its original TLS base and no live/unjoined descendants or owned registered mutex.
Pending output pointers into that child's private region are refused. A pending parent join is
validated before any exit mutation, including the saved caller PC, actual target and output address.
The callback-free wrapper releases only that child's TLS, records the unmodified 64-bit return value,
and stops executing the guest thread. Its stack remains mapped as a joinable zombie until its real
parent joins that exact thread ID, or is reaped immediately if that join was already pending.
Raw exits retain their earlier TLS lifecycle. Main-thread wrapper exit and parent orphaning are
outside this bounded profile; no silently simulated callback, join, or process exit.

Owned tests exercise all-wrapper and mixed raw/wrapper guest execution, both join orders,
full-width exit status, independently mapped slots, invalid TLS base, main wrapper refusal,
unadmitted callback registration, outstanding descendants, held mutex, pending output into
the exiting child's TLS, real guest read failure after TLS release and observer-induced invalid
saved main join. In the last case the wrapper refuses before releasing TLS or changing the
exit/join counts or result addresses.

Pinned public `RPCS3/ps3autotests` event-flag ELF at commit
`b5cff063354cbfaa8027621f39561e4a2a1543dc` is not bundled.
With independently verified STWX support, the ordinary seven-context profile naturally stops
at 181981 retired, 1917 exact TTY bytes, on the first wrapper import. The new profile retires
203875 instructions (175326 main, 27479 master, five siblings 214 each). All five siblings
actually call the wrapper with value 0 and their own TLS, and all five TLS regions are released.
Their stacks remain mapped because no guest joins them. The master attempts the same wrapper
with value 0 but is explicitly refused because of those unjoined children. Actual flag states
show 14 set wakes and no waiting flag; six actual sleeps completed. Virtual clock: 6000001 us.
TTY: exact 2078/2790 reference bytes (161 additional bytes versus the STWX profile).
No guest process exit or fabricated join is claimed.
