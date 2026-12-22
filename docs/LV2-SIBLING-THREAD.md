# Opt-in fourth PPU context: two children of the admitted master

`cellseed --lv2-cell-page-thread-sibling-sync FILE [budget]` extends the
bounded 0.49 nested profile by one additional sibling of the original
nested worker, created by the same master. Existing pair/nested/event/sync
limits and behavior remain unchanged. The new mode admits main, one
main-created master, and at most two joinable children of that master.
No peers created by main, deeper children, detached creation, sibling
slot recycling, or general priority scheduler are admitted. The first
nested child requires the observed priority 1500; the additional sibling
requires the actual observed request priority 1501. Stack request
4096, compact executable descriptor and joinable flag remain mandatory.
Each accepted creation records its actual caller and requested priority,
argument, descriptor, output and name. The last attempted request is
separate from the last accepted one.

Three separate child stack/TLS slots use distinct guarded data-only
guest mappings; the third slot is explicitly opt-in on a fresh process
address space and not available under default Memory allocation. The
older slot addresses and two-slot default capacity are unchanged. Each
child receives the original pristine ELF TLS template and separate
system area/BSS, not its parent's changed TLS. The logical PPU IDs and
priority queries refer to actual admitted contexts. No guest heap quota
is charged for these bounded mappings.

Raw join 44 is now resolved by the specific requested child's ID and
recorded parent, not by an assumed next context index. A parent can join
its siblings in either order. If child A genuinely exits while the parent
is waiting for child B, A remains exited/mapped and the parent's pending
join and both output locations remain untouched. Only B's actual exit
can complete that pending join; later an explicit join on A retrieves
A's true exit result and reaps only A. No child exits while it has live
or unjoined descendants. The new sibling mode also rejects writing a
join result into another child's private mapping (including its target),
which may be reclaimed independently; the parent's own stack is valid.
The existing pending-join CPU/PC/arguments and pointer validation remains.
No fake join, exit, or release for a sibling fault, failed create, foreign
caller, malformed output or admission limit.

The deterministic one-instruction runnable-context rotation generalizes
to four admitted contexts. Prior two/three-context traces and tests retain
their exact results. The same limited event and lightweight mutex rules
apply with actual context IDs; owned fourth-context event wake and mutex
handoff are covered. Multiple pending waiters on one object with an
additional runnable producer remain explicitly outside this bounded model.
No timer sleep or physical scheduler timing has been added; the original
program's raw timer sleep has not yet been reached.

## Actual owned and original verification

`make test-lv2-sibling-thread` generates 14 owned compact ELF cases.
First-first and second-first joins both actually complete: 506 retired
(main123/master153/first107/second123), creates3, joins3, exits3, IDs4.
The second-first path has only two blocked joins because the first sibling
actually exits before the later join; an independently observed step
shows the exited first sibling still mapped when the second sibling is
joined. A sibling fault retains the already exited first child without
fabricating a join (441 retired, exits1/joins0). Actual fourth-context
flag wake548 and mutex handoff778 complete. Negative cases include bad
descriptor/priority, detached create, further sibling, foreign joins,
early parent exit, output in another sibling's stack, and a real second
sibling guard access. Direct C++ observer checks exact guest outputs,
slot guard/NX and heap quota, both orders of specific reaping, sliced
budgets, creation requests, TLS independence and actual scheduling.

Pinned unchanged [public RPCS3 ps3autotests event-flag homebrew](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_event_flag):
`make test-public-sibling-sync EVENT_FLAG_ELF=... EVENT_FLAG_EXPECTED=...`
pins both inputs, runs normal CLI and independent full TTY observer.
The exact reference prefix remains **1881/2790** bytes, SHA256
f1ce03d031934c8a141872740118cc54bd3c6bee6656021a5f9ad0ecbc45d215
(no additional TTY bytes vs 0.49). Actual retired **176441**:
main175326, master1001, first child76, second child38. Three genuine
creates, parent actual blocked join, all workers live, no reaped join
or guest exit. The last selected context 1 (master) genuinely reaches
its third sibling create request sysPrxForUser:0x24a1ea07 PC0x1ff0028.
The direct accepted/request observation reports the same actual output
0xd0102f70, descriptor0x20090, name0x1bfe0 in both requests. Accepted:
caller0x1000002, argument1, priority1501, stack4096, flags1. Refused:
same caller, argument2, priority1502, stack4096, flags1. This is the
natural next blocker, not a stub success. Old 0.48 and 0.49 profiles
retain exact original 176251/176327 retired and 1881 bytes; the external
ELF and expected bytes are not bundled. No full guest exit, gameplay,
game launch, or FPS is claimed.
