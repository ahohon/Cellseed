# Owned dormant SPU group exception-queue reference

An opt-in scope, disabled by default, models the attachment and detachment
of a SPU thread group's exception event queue. The public MIT PSL1GHT
[sys/spu.h](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/sys/spu.h)
declares raw syscall 185 with (group, queue, eventType), raw 186 with
(group, eventType), and `SPU_THREAD_GROUP_EVENT_EXCEPTION` as 2.
This deliberately does not implement run-event type 1, exception
delivery, interrupts, scheduler callbacks, or SPURS initialization.

Only the owning main PPU, its memory, and a completely initialized,
dormant normal SPU group with live immutable image and exact reserved
group backing can attach one existing owned PPU event queue. Every
member is checked. Duplicate, unknown, foreign, incomplete, started,
and unsupported type requests remain explicit model-limit stops.
The group link and its distinct queue reference are committed together.
Thread USER-port references and their counters are independent; both
kinds of link block queue destruction. Group destruction releases both
reference kinds without synthesizing events. Process exit clears owned
registries. Starting a group with an active exception attachment is
unsupported until exception delivery itself is validated.

Optional target:
`make test-public-psl1ght-spu-group-exception-queue SPUTHREAD_ELF=... SPURS_ELF=...`
checks both pinned original plaintext homebrew ELF hashes. The direct
test executes the real public sputhread startup prefix, then deliberately
replays raw syscall instructions with controlled register arguments.
It is not a new unmodified executable exercising these calls.
It checks all 1..6 member counts, independent common USER attachment,
queue destruction and teardown, duplicate/type/ID/foreign refusals,
group start refusal with the exception link attached, and unchanged
queue storage, registers, quota, private dormant LS and guarded memory.
The untouched original SPURS instance-review trace must remain identical
with the new gate off and on; the actual unsupported instance initializer
is not bypassed. No protected payloads or game files are used.
