# Isolated virtual finite event flag timeout

Opt-in profiles `--lv2-event-flags-timed` (direct) and
`--lv2-cell-page-event-flags-timed` (compact) extend the private,
single admitted CPU/Memory event flag model. Earlier state and immediate
profiles are unchanged. Only finite unsatisfied waits (syscall 85) with
timeout 1..1,000,000,000 microseconds enter the existing deterministic
LV2 virtual wait state. No host clock, sleeping, thread or IRQ scheduler,
external signal, IPC, or global timeout assumption. No RSX device context.
Infinite wait, above-cap and overflow deadlines stop without mutation.

The syscall retires once and retains an opaque pending record with flag ID,
pattern, output pointer and resume PC. A poll before the monotonic deadline
returns timer-wait with no additional instructions, register writes or output.
Only the same admitted CPU/Memory pair can complete the wait, including
zero-budget completion. At expiry revalidate live state and output;
return CELL_ETIMEDOUT with full current (unchanged) flag pattern and no
clear. Invalid resume context/output stops model-limit before writing.
The CLI fast-forwards its already existing virtual sleep driver only if
instruction budget remains. No signal-producing second thread is modeled.

ABI: [RPCS3 event flag implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.cpp)
models deadline expiry as ETIMEDOUT and stores current pattern.
[Header](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_event_flag.h).
Pinned [ps3autotests event flag test](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_event_flag)
includes actual one-microsecond unsatisfied wait and its expected return.
Independent state machine, no copied scheduler code. No reference output
is consulted in guest execution.

`make test-event-timed test-event-immediate test-event-flags test-lv2`.
External-only observer: `make build/inspect_public_event_timed`,
then `python3 tools/verify_public_event_timed.py build/cellseed ELF EXPECTED`.
First wait at 25053 retires once, early poll retires zero, deadline 1us,
actual timeout at virtual 1us. Next natural stop syscall 132 cancellation,
PC 0x1b43c, retired 116164. Exact 1214/2790 bytes (previous 260); no
guest exit, no modeled cancellation. Exact hashes pinned by verifier.
External inputs not packaged.
