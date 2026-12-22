# Isolated second PPU proof (not production LV2 thread support)

The owned fixture uses the real sysPrxForUser:0x24a1ea07 import and compact
entry/TOC pair, guest u64 thread ID output, argument, priority 1500,
stack request 65536, joinable flag 1, bounded guest name. It executes
a separate actual Ppu context with an NX 64 KiB guest-owned stack.
One-instruction deterministic round robin; raw44 main join suspends only
the main while worker runnable. Actual worker raw41 captures its 64-bit
exit value; only then join writes output and frees worker stack. Budget
and fault stops never complete join; rejected create leaves ID untouched.
No TLS segment, TCB, priority scheduling, detached/interrupt flags,
device or general syscalls. This is a separate fixture tool, not a working
general sys_ppu_thread_create implementation, not integrated in Lv2Process.

ABI references: [RPCS3 create wrapper](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/sys_ppu_thread_.cpp),
[raw thread calls](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_ppu_thread.cpp),
[PSL1GHT header](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/sys/thread.h).
Independent implementation. Public original lacks a compatible model:
main TLS r13=0x1fd8000; first create descriptor=0x20098 entry=0x11630
TOC=0x280a8, stack=4096, priority=1500 flags=1, output=0xd0100d60.
Pinned observer stops at import 0x24a1ea07 #175295, exact 1863/2790
bytes. No thread created in the authentic ELF. Need real per-thread TLS
template/TCB, 4KiB guarded stack region, global clock and independent
thread state, ready/blocked queues, priority and event flag waiters,
thread-specific syscalls and locks, join/exit cleanup. Never fake success.

Run make test-ppu-thread-pair; make build/inspect_public_thread_create
then python3 tools/verify_public_thread_create.py build/cellseed ELF EXPECTED.
Owned normal 97 retired (55 parent,42 worker), 1 blocked join, real exit 0x47,
shared 0x2468, stack reclaimed. Sliced 1/7/19 identical. Detached/bad descriptor
reject at28; fault81 and budget70 preserve uncompleted join result.
External inputs not packaged.
