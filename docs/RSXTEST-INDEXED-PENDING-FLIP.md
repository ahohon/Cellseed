# Original indexed/font flip submission (pending only)

The original pinned open RSXTest naturally calls `gcmResetFlipStatus`
(cellGcmSys b2e761d4) and `gcmSetFlip` (dc09357e) after its committed
indexed/font second PUT. The existing opt-in SDK enqueue path accepts
only an owned registered display buffer and appends the actual command
without touching PUT, GET, labels, display status or timing.

The original then executes its actual third PUT (24 bytes, SHA-256
3b1d4308a142ae699fd0e7368b7234b0b655e92c7fa97b8593deb7de8ab3e26e):

```
00040a74 00000001 00040310 00000000 0004feac 00000000
```

This restores depth test and blending after the SDK font pass, followed by
the registered display buffer 0 flip command. The new separate explicit
single-use `enable_rsx_indexed_flip_submission` permits only that complete
owned transaction after a previously successful indexed/font/label
publication and the actual SDK append. It validates reference provenance,
registered display and committed surface identity, mapped FIFO/current/GET,
prior label, waiting/reset state, all six words and counters. Invalid or
truncated input, state mismatch, wrong ID, or later tail preserves the prior
committed state and actual GET. No partial prefix execution is allowed.

The accepted PUT commits only real depth/blend restores, GET and a logical
pending descriptor; it does not mark status DONE, emit a timing or vblank
signal, make a capture, present a host image, or claim display completion.
The original PPU then naturally stops at `gcmSetWaitFlip` (983fb9aa) with
5,212,284 retired/158 imports and GET=PUT=0x1d04. The gate-off observer
retains the FEAC refusal at IO0x1cfc. All source/attachment/label guards and
clock remain unchanged. The uncalibrated ideal render, reference-init and
dither flags remain explicit.

Public ABI/source: [pinned PSL1GHT GCM exports](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/libgcm_sys/exports.h)
and [pinned RSXTest utilities](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtest/source/rsxutil.cpp).
These establish source/API intent, not physical hardware timing.

After regenerating the checked open sample witnesses, run:

```sh
make test-public-psl1ght-rsxtest-original-pending-flip RSXTEST_ELF=/path/to/rsxtest.elf FONT_WITNESS_DIR=/path/to/witness INDEXED_FONT_EXPECTED_RGB=/path/to/ideal.rgb.bin
```

The separate mode `flip-gate-off` verifies the unchanged natural strict
refusal; `valid` verifies the authentic pending submission. Negative
replays are explicitly mutated controls, not original progress.

## Indexed SDK wait enqueue and the fourth original publication boundary

A separate pre-execution opt-in, `enable_gcm_indexed_wait_flip_enqueue`,
allows the original pending `gcmSetWaitFlip` void call. The immutable
pending descriptor, previous backend label and context owner, three
publications, committed display/surface identity, live PUT/GET/REF, prior
FEAC command, SDK cursor, callback and complete mapped 12-byte segment are
validated before any write. The existing public-reference wait command
encoding (see [XRGB wait enqueue](RSXTIMESTAMP-XRGB-WAIT-FLIP-ENQUEUE.md))
is appended as `00080064 00000010 00000000`; only CURRENT and these three
FIFO words change, never the argument registers, labels, flip state or clock.
Strict `valid` mode still stops at the unsupported wait import without this
new opt-in. The explicit `wait-*` mutations test wrong and high-bit context,
stale callback/cursor/GET/backend label/flip ID and segment bounds, with
unchanged guard memory, FIFO/control words, and pending descriptor on refusal.

The pinned original [rsxutil.cpp](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtest/source/rsxutil.cpp)
actually appends the wait, toggles its buffer, sets the next target and
returns to the draw loop before its next status poll. After the genuine
enqueue at 5,212,284 retired / 158 imports, the unchanged guest advances
40,967 instructions / 12 imports to its actual fourth PUT store (PC
0x1afb8, opcode 0x913f0000; 5,253,251 retired / 170 imports). The guest
writes PUT=0x2928; GET remains 0x1d04; CURRENT=0x20102928; REF=0xffffffff.
The authentic 777-word (3,108-byte) queued batch has SHA-256
`83dd0324b0d1340e28fa23213add6cf6bfa6d9f588b2b3442b7e6390fee04ee5`.
It starts with the wait acquire, then the owned buffer 1 surface (color
offset 0xf1f6f80, pitch 5120, 1280x720) and new draw state; its final
backend label release encodes value 2. The whole batch refuses while
buffer 0 remains pending and WAITING; no additional callbacks, no CPU
status query, no label update, no color/depth change, no completion,
second rendered frame, physical timing, or game progress is claimed.

Use the above test target with `RSXTEST_PENDING_FLIP_MODE=wait-valid` to
reproduce this authentic boundary and hash. Without the mode selector,
it runs the previous ten submission cases, nine wait cases and the eleven
explicit completion/acquire cases below.

## Explicit logical completion and separate diagnostic acquire prefix

The optional `enable_rsx_indexed_flip_completion_model` admits a host-injected
logical completion only in the wait-only queued state before the next
publication; the authentic test injects the event immediately after the
actual SDK wait append. `deliver_rsx_indexed_completion` takes the live main
PPU/memory plus the explicitly selected context generation, display buffer
ID and prior FEAC IO address. It revalidates the committed indexed/font and
backend-label witnesses, registered owned A0 surface, the previous complete
six-word third PUT, exact queued acquire, callback, context cursor and
PUT/GET/REF. Only the reserved slot 1 comparison word changes from its
initialized model marker to zero. The adjacent marker words are preserved,
all other labels/control/FIFO/attachment bytes are unchanged, and the
logical status becomes DONE. No clock change, predicted delay, guest status
query, IRQ, vblank, callback, scanout, present, or new readback is produced.
The immutable event stores the prior pending submission, wait address and
slot markers, with explicit `logical_only` quality. Physical fidelity is not
asserted. A repeated event, wrong PPU/memory, stale owner or corrupt label,
queue, context or control state refuses before writing anything.

An independently enabled `enable_rsx_indexed_wait_acquire_prefix` is a
bounded **diagnostic prefix** policy, not the default atomic batch path.
At the actual original fourth PUT, it revalidates the completed event,
prior owner, status, marker and exact published offset/acquire packet.
The bounded diagnostic requires a queued suffix and consumes only the
validated acquire packet's 12 bytes; the actual suffix remains unsupported.
A stand-alone wait-only publication is not admitted by this profile. GET advances from 0x1d04 to 0x1d10, the immutable
acquire record is retained, and the pending descriptor is retired to its
completion history. The original naturally stops at the unsupported
suffix header 0x00040194 with value 0xfeed0000 (PUT 0x2928; REF unchanged).
The ordinary whole-batch count remains three; both A0/A1 and depth, source
and guarded storage, all FIFO words and all labels are unchanged by this
prefix. No second renderer invocation or second frame has occurred.

With either gate disabled, the event absent, a stale label, a corrupt
comparison slot, a wrong header/offset/value, or a truncated acquire,
GET remains 0x1d04 and no acquire witness is created. If a valid explicit
completion already happened, its DONE state/witness remains durable even
when a separately malformed acquire fails. Tests via the pinned original
include `completion-event-controls` independent host-event mutation
failures (all restored before guest execution resumes) and separate original
fourth PUT perturbation replays. The `completion-valid` run has no host
mutation of guest data except the explicit logical event itself and its
normal emulated SDK behavior. Use `RSXTEST_PENDING_FLIP_MODE=completion-valid` with
the target above; the original unchanged first and fourth FIFO witnesses
retain their SHA-256 values. This is not a full fourth publication, a
second rendered frame, physical display behavior, or game progress.

## Fourth original PUT: explicit whole second indexed/font transaction

The separate `enable_rsx_indexed_second_draw()` profile is mutually exclusive
with the diagnostic acquire-prefix gate. The original guest must already have
executed the wait append and the explicitly caller-injected logical completion
must satisfy the previous live pending context. Validation checks the complete
three-word acquire, exact owned previous pending surface and label, and
bounded 777-word publication. It advances the staged cursor past the acquire
without changing live GET, preserves all prior reference-initialization
origins (including explicit depth/blend restores), and parses the genuine
remaining FIFO with the same bounded indexed and font renderer as the first
publication. No replay of previous pixels and no host-generated guest command.

The complete second surface must match registered display buffer1, be disjoint
from buffer0 and the depth attachment, and preserve the original depth backing.
The full color and Z/S clear must match the new owned frame, all source and
literal ranges remain disjoint from the previous color surface, and the real
terminal label254 transitions from 1 to 2. Only after both actual indexed draw
callbacks and the actual font callback succeed are active row pixels, validated
literal writes, label, GET and state committed. The initial committed label
witness is retained separately from the second witness. The first immutable
logical completion and new acquire record are retained; pending buffer0
is retired. No second flip submission, status query, physical display timing,
scanout, IRQ or presentation is simulated.

Authentic original pinned open RSXTest PPU 5,253,251/170 after the real fourth
STW, GET=PUT=0x2928, four publications, next PC 0x1afbc; actual 777 FIFO words
SHA-256 as above. Two indexed scopes evaluate 54,685 + 61,951 = 116,636 actual
ideal mathematical fragment calls at depth pass, followed by 288 font samples
(87 changed pixels). Private staged render output is byte-for-byte identical
to the separately derived ideal reference for the queued second scene; the
actual committed backing is read back and checked pixel by pixel. All 921,600
RGB/Z pixels, X preservation, previous buffer0 and guarded read-only input
bytes agree with that independent reference and memory-ownership contract.
The actual committed second buffer RGB hash is
`a0afff591c10126cd8cdb70d2481e9159e6326f2b94fc17d0c648901b4e374b0`,
depth hash `db9ce2542617e47ad30c31a2fdc983cfd9b423f45002aef9807d7c2585300a1f`.
46,148 RGB pixels differ from the previously committed ideal buffer0.
These are uncalibrated ideal model results for an open guest, not physical PS3
accuracy, measured FPS, or commercial gameplay.

Independent optional evidence derives actual second-scene inputs from a
read-only capture at the fourth pre-STW boundary: the previous public 815-word
FIFO's initial twelve bootstrap packets are replaced with an actual wait
acquire; all other 214 headers match at uniform IO displacement. Only eleven
packets change arguments (target, five VP constant uploads, four FP literal
packets, label value). Separate RN-even vertex math matches independent
rational evaluation for 2,147 actual vertices; two geometry paths independently
match all 7,372,800 Z24/owner bytes, 841,689 interpolation words, and both
ordered/deferred ideal RGB/depth outputs. Independent FP checks compare 5,701
winner samples and 3,645 ordered probes (718 later overwritten); independent
font oracle matches all 288 samples and final RGB bytes. No raw image or
homebrew ELF is bundled in a source release.

Optional fourth replay extends the existing target without changing its prior
30-mode default. Supply independently regenerated, hash-pinned private
`frame2-sphere-fp.bin`, `frame2-donut-fp.bin`, `frame2.rgb.bin`, and
`frame2.depth.bin` in `RSXTEST_FRAME2_REFERENCE_DIR`, together with the existing
pinned witness arguments. `RSXTEST_PENDING_FLIP_MODE=wait-fourth-valid` runs
the authentic validation; `RSXTEST_PENDING_FLIP_MODE=fourth-all` adds separate
controls for missing completion, gate-off, wrong target, bad acquire, late
backend label, indexed renderer refusal and font renderer refusal. Input data
and label snapshots are compared on refusal and no partial acquire, render,
GET, metadata, or new second witness commits. The prefix-only gate and original
strict wait/flip boundaries remain independent.


## Second SDK enqueue and fifth logical pending PUT

Following the authentic first acquire and disjoint second indexed/font buffer
commit, a separate explicit opt-in admits the SDK enqueue for buffer 1. The
unchanged open guest issues six real fifth FIFO words (24 bytes, SHA-256
`c31806db35633ca1a73f5ae6f44cb05db09f3e76f29b73fd739b6e05dc51b253`).
The append-only mode refuses the fifth PUT at PC0x1afb8, 5,253,515 PPU / 175
imports, PUT0x2940 and GET0x2928, four publications. A separate exact
pending submission gate validates ownership and the previous acquire,
commits all six words, restores depth1/blend0 and leaves a pending buffer 1
with GET=PUT0x2940 and five publications. The prior color/depth backing,
first acquired owner, labels and guards stay intact. Three negative modes
for each new gate preserve the earlier refusal. An independent observer
then reaches the genuine `gcmSetWaitFlip` import at 5,253,536 / 176.
No second completion, physical presentation, cadence, or game frame is
claimed.


## Second SDK wait append

A separate preselected second wait gate validates the actual pending buffer1,
its current and label state, and the historical first completed acquire
(including the three preserved marker words adjacent to its zero equality
word). The unchanged guest executes `gcmSetWaitFlip`, appends its real
three words, CURRENT0x2010294c, retaining GET=PUT0x2940 and five full
publications at 5,253,536 PPU / 176 imports. The historical first wait EA,
previous two backed frames and depth, labels, registers and clock remain
unchanged. Four negative modes retain CURRENT0x20102940, and attempted
second completion is explicitly refused. This is a queued guest command,
not an executed second acquire, logical completion or physical display.
