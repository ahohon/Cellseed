# Opt-in fifth PPU: third sibling and observed virtual seconds sleep

`cellseed --lv2-cell-page-thread-third-sibling-sync FILE [budget]` extends
the bounded 0.50 sibling model with exactly one additional child of the
same master. Main has one child, master at most three admitted siblings:
priority 1500/1501/1502, each 4096-byte joinable stack. No deeper child,
additional sibling, detached creation, slot recycling or general priority
scheduling is admitted. Fourth worker memory slot is separately opted
into on a fresh process; default two-worker capacity and 0.50's explicit
three-worker capacity remain unchanged. The four disjoint data-only
stack/TLS mappings and each logical PPU ID/actual creation priority are
independently validated. Parent-indexed joins and actual target-specific
reaping remain required. Unrelated exited siblings retain their mappings
until specifically joined by their actual parent.

The original pinned homebrew naturally reached raw syscall 142 after
the third sibling was actually created. Primary public ABI sources
identify this as `sys_timer_sleep(u32 seconds)`:
[syscall table](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp)
and [seconds sleep implementation](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/sys_timer.cpp).
This mode alone admits raw142 using the bounded deterministic scheduler.
A positive request at most 1000 seconds records the original guest
seconds, already-advanced PC, syscall number, caller and finite virtual
deadline in microseconds. The actual requesting CPU cannot retire further
instructions until completion. Zero seconds returns success without a
timer; the existing one-instruction runnable rotation applies. Out-of-
profile bounds stop without registering a sleep. No raw141 addition,
host sleep, instruction-count wall time, artificial cadence, asynchronous
timer object or PS3 real-time accuracy is claimed.

The virtual clock advances only when **no admitted context can run**,
to the earliest finite event/mutex/sleep deadline. Before advancing time,
all due waiter outputs and sleeping CPUs' saved PC/arguments are validated
together. Only an actual finite deadline wakes that CPU with status zero.
Other pending requests, unrelated contexts and memory are unchanged.
If no runnable context has a finite deadline, stop explicitly rather
than force completion. The previous pair/nested/sibling profiles still
refuse this new raw sleep path, and their prior deterministic traces
remain unchanged. Existing bounded event/mutex single-waiter restrictions
also remain unchanged; multi-producer/multi-waiter priority policy is not
invented.

## Actual verification

`make test-lv2-third-sibling` generates 20 owned compact ELF cases with
actual imported creation, TLS, identity, priority and parent-indexed join
paths. Both join orders (third first or first first) retire710 instructions
(main132/master208/first107/second123/third140) and actually create four,
exit four, join four, and release all child mappings. The two other
siblings may exit first and remain mapped until their own joins. Fifth-
context flag wake752 and mutex transfer985 complete. Actual raw142 positive
sleep715 completes at virtual1,000,000us, zero715 has no time advance,
out-of-bound528 refuses, ordered two deadlines715 completes at 1s then2s,
equal deadlines715 complete together at 1s, and main sleep715 resumes
only after child work. Negative cases include faulted producer, bad
priority/descriptor/detached creation, next sibling refusal, foreign join,
private output alias, parent exit while children live and guard access.
Direct C++ observer verifies actual guest memory, four disjoint stack/TLS
slots, parent-specific result timing, no fake output, budget fragmentation,
no externally supplied clock advance, actual sleep/deadline transitions,
and tampered main sleep refusing clock completion.

Pinned unchanged [public RPCS3 ps3autotests event-flag homebrew](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_event_flag):
`make test-public-third-sibling-sync EVENT_FLAG_ELF=... EVENT_FLAG_EXPECTED=...`
pins both inputs and compares actual normal CLI and full direct TTY.
Exact prefix remains **1881/2790** bytes, SHA256
f1ce03d031934c8a141872740118cc54bd3c6bee6656021a5f9ad0ecbc45d215
(no additional bytes vs 0.50). Actual **176528 retired**:
main175326, master1039, first nested79, second46, third38. Four real
creates, main genuinely blocked on its worker, all four workers live,
no joins completed and no guest exit. Actual raw142 caller0x1000003
requests 1 second, deadline1,000,001us; sleep pending1/completed0;
virtual clock remains1us because the master can still execute. One
real flag waiter is also pending. Actual accepted create caller0x1000002
arg2 priority1502 stack4096 flags1 and refused next sibling create same
caller arg3 priority1503, output0xd0102f70 descriptor0x20090 name0x1bfe0.
The final selected context is master (index1), natural blocker
sysPrxForUser:0x24a1ea07 PC0x1ff0028. Old 0.48/0.49/0.50 profiles retain
their exact pinned TTY/retired traces 176251/176327/176441.
No external binary/reference data shipped; no full guest exit, game
launch or FPS claimed.
