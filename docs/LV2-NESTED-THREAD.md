# Opt-in third PPU context: one nested joinable child

The explicit `cellseed --lv2-cell-page-thread-nested-sync FILE [budget]`
profile extends the 0.48 sync model with a bounded third PPU. Existing
pair/event/sync entry points retain their previous two-context limit.
The context table admits the original main, exactly one main-created
worker, and exactly one child created by that worker. No main-created
peer, second sibling, deeper nesting, detached thread, slot recycling or
general priority scheduler is admitted. Each create still requires the
verified compact descriptor, 4096-byte stack, priority 1500 and joinable
flag. Each child records the actual parent context, argument, entry/TOC,
requested priority and distinct logical ID.

Both child instances have separate 4 KiB guarded NX stacks and bounded
TLS data/system areas at disjoint guest addresses; each receives the
pristine loader-validated TLS image, not its parent's changed TLS.
The second slot is separated by 0x10000; existing slot 0 addresses and
all default Memory behavior are preserved. No additional guest heap
quota is consumed. Release of a particular nested stack/TLS cannot
release or overwrite its parent. The worker's priority query returns
only its actual admitted requested priority, including the nested child.

The scheduler deterministically retires one instruction per runnable
context in round-robin order. In old two-context profiles the order is
unchanged. Main waits can coexist with the worker's own pending join.
Raw join 44 is admitted only between a caller and its actual child.
The join records the caller's request, PC and output; the child must
genuinely execute raw exit 41. Only then can that specific parent be
resumed and only that child's stack/TLS reclaimed. A nested parent's
own stack is a valid join-output location; the child's reclaimed stack
or TLS are not. Pending joins revalidate the caller's request before
any reaping or output. A non-parent join, malformed descriptor,
out-of-capacity create, bad output, worker fault or early parent exit
never creates a successful synthetic join. A child cannot exit while
its own nested descendant remains live or unjoined.

The 0.48 bounded event/mutex services address the actual context
instead of a fixed second CPU. Mixed wait deadlines keep their
existing virtual policy; no instruction-based timer, sleep implementation
or physically timed scheduler is introduced. Set/cancel and mutex
handoff remain limited to one waiting target when another context acts.
In the three-context profile, a second unsatisfied wait on the same
multiple-waiter flag and a second contended waiter per owned mutex
are explicitly refused rather than inventing a three-way priority
order. The older two-context simultaneous flag deadlines remain
supported. Actual third-context event wake and mutex ownership transfer
are tested; callbacks, device events and arbitrary imports remain out
of scope.

## Verified owned and original inputs

`make test-lv2-nested-thread` generates 15 owned compact ELF cases.
Normal executes actual two creates, two blocked parent-specific joins,
two exits and two reaps (331 retired: main117, worker107, nested107;
three identities). Early nested exit then immediate join (453 retired),
actual nested-to-parent flag wake (364), and parent-to-nested mutex
handoff (599) complete. Other cases explicitly refuse nested fault,
detachment, bad descriptor, foreign join, early parent exit, sibling
or deeper create, output in a reclaimed stack, nested guard access,
or unsupported second flag waiter. Direct C++ observer verifies
guest memory/TLS, separate guard/NX and heap quota, real nested stack
result before parent reaping, sliced budgets, foreign context denial,
and a deliberately corrupted pending parent join refusing reaping.
No external binary needed for these fixtures.

Pinned unchanged [public RPCS3 ps3autotests event-flag homebrew](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_event_flag):
`make test-public-nested-sync EVENT_FLAG_ELF=... EVENT_FLAG_EXPECTED=...`
pins both inputs and compares actual direct TTY bytes. Exact reference
prefix remains **1881/2790** bytes, SHA256
f1ce03d031934c8a141872740118cc54bd3c6bee6656021a5f9ad0ecbc45d215
(no additional TTY bytes over 0.48). Actual retired **176327**:
main175326, master963, nested38; two genuine worker creates, main's
blocked join, both workers live, no reaped join or guest exit.
The last selected context 1 (master) genuinely reaches its next sibling
create import sysPrxForUser:0x24a1ea07 at PC0x1ff0028, explicitly outside
the one-nested-child model. The first nested worker has actually executed
38 instructions. The prior 0.48 profile still naturally stops at
176251 retired and exact 1881 bytes. Neither is completion of the
original event-flag program or game execution. No external ELF or
reference data is shipped.
