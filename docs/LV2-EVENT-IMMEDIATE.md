# Opt-in immediate event flag operations

New direct `--lv2-event-flags-immediate` and compact
`--lv2-cell-page-event-flags-immediate` profiles extend the existing
process-private 32-object flag model. Previous profiles and their stops are
unchanged. No threads, queues, IPC, interrupt, cancellation or scheduler.
Syscalls 85/86 take ID, 64-bit bit mask, 32-bit mode, optional 64-bit result
pointer; 85 also takes 64-bit microsecond timeout. AND tests all mask bits,
OR any bit; on successful operations result is the full pre-clear pattern,
CLEAR removes the mask, CLEAR_ALL zeros the pattern. Zero-mask AND is
satisfied. Invalid modes and stale IDs return EINVAL/ESRCH, valid output
zeroed; invalid non-null pointer rejected EFAULT without state mutation.
Unsatisfied trywait returns EBUSY with zero output. Unsatisfied wait always
stops model-limit without changing guest registers/result/object, whether
timeout is zero or nonzero. No fabricated timeout.

ABI references: [RPCS3 event flag implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.cpp),
[header and mode constants](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.h),
[syscall table](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp).
Independent implementation of narrow state semantics, not copied scheduler code.

Tests: `make test-event-immediate test-event-flags`.
External-only observer: `make build/inspect_public_event_immediate`;
`python3 tools/verify_public_event_immediate.py build/cellseed ELF EXPECTED`.
Pinned public input from [ps3autotests](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_event_flag).
First wait is genuinely unsatisfied (pattern 0, mask 1, AND, timeout 1 µs).
Verified natural stop syscall 85 at PC 0x1b298, retired 25,053, exact
260/2790 TTY bytes, unchanged result/registers and flag. Prefix cannot advance
without a real time/scheduler model. No guest exit. External inputs excluded.
