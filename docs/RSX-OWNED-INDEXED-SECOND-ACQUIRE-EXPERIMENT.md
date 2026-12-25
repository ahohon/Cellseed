# Explicit owned second wait-acquire diagnostic prefix

This opt-in experiment does **not** implement the complete sixth PUT, a third
rendered buffer, physical flip completion, scanout, vblank/IRQ, calibrated
hardware timing or gameplay. It extends the existing [authored two-epoch
reference model](RSX-OWNED-INDEXED-TWO-EPOCH-EXPERIMENT.md) with a single
separately enabled diagnostic acquire prefix, analogous to the earlier
[one-shot first acquire prefix](RSXTEST-INDEXED-PENDING-FLIP.md). Default
launch, the strict original verifier, and the previous two-epoch diagnostic
remain unchanged. There is no default test or ordinary launch dependency.

## Narrow explicit model and boundaries

The pinned MIT PSL1GHT sample [rsxutil.cpp](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtest/source/rsxutil.cpp)
orders a real flip, guest flush, wait append, next target, draw and later
poll/reset. The existing modeled SDK wait append emits three incrementing
command words: `00080064 00000010 00000000`, the reserved comparison slot1
and equality zero. The first completed/acquired generation, original first
markers, registered disjoint backed A0/A1 and depth, complete second draw
and backend release2, fifth pending flip id1 and exact historical wait are
already verified prerequisites. The second explicitly caller-delivered
logical event preserves that already-zero slot and all three adjacent
markers. Equality alone does **not** establish completion. The new path
requires its distinct recorded logical second event, not default or
inferred DONE, alongside the retained first completion and acquire history.

The host must enable `enable_rsx_indexed_second_wait_acquire_prefix()`
**before execution**, independently of `enable_rsx_indexed_second_completion()`.
There is no implicit upgrade from any prior mode. On the genuine next
777-word bounded publication, it validates the complete three-word wait,
matching prior second event/pending descriptor and backend owner, all
first-generation historical checks, context/current, mapping, live PUT/GET/REF,
semaphore markers and actual immediate suffix header/value `00040194
feed0000`. No semaphore rearm, new status, guest-memory event or renderer
operation is inferred. Only the exact 12-byte prefix advances GET, archives
its separate `RsxIndexedWaitAcquireWitness` for buffer1 and retires the
active pending id1; its immutable second logical completion remains, and
first historical completion/acquire remain intact. The status/clock, label
bank, REF, command queue bytes, current and both previously backed attachments
and depth are unchanged. The actual guest PUT write itself is retained.

The next unsupported command is refused **before any suffix parsing or
mutation**. The complete publication count stays five. The diagnostic
returns `model-limit` at the genuine guest PUT store and further CPU run
remains terminal; this is intentionally a *partial-prefix* diagnostic, not
a whole transaction or proof of arbitrary later commands. If any validation
fails, there is no prefix advance, second acquire witness or pending
retirement. A previously accepted logical second event remains durable even
when a separately malformed next publication is refused.

## Independent authored fixture and exact inputs

The optional fixture does not execute any original or rebuilt external ELF.
`tools/make_owned_indexed_second_acquire_fixture.py` authors the same ordinary
PPC entry, actual mapped memory, two existing indexed/font draw publications,
SDK flip/wait and poll/reset sequence as the independent predecessor. It
copies only the publicly open witnessed command/data bytes; after the actual
second wait import and host explicit logical event, it copies the witnessed
sixth suffix **excluding** the three SDK-written wait words, followed by its
own actual PPC store to PUT. This is newly authored guest code, not original
sample identity or a reconstruction of a commercial executable.

Provide the 13 previously pinned witness files from the exact predecessor
(see [inputs/provenance](RSX-OWNED-INDEXED-TWO-EPOCH-EXPERIMENT.md)) and an
additional `observed-next-fifo.bin` (3108 bytes, SHA256
`56e001f896bb5bd0d8f4a839e42b85efc92c5563ac63a3c905cdefd8de07270c`). This
additional witness is from a **separate, independently rebuilt** unchanged
open PSL1GHT sample at source commit
`280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca`, using the pinned official SDK and
source-built rsx-cgc, ELF SHA256
`02dfbcddbd40ffb5ff5200d642375fc6e604a839e17a346c12952dc95fa32589`.
The rebuild did **not** match the previous original ELF SHA256
`b7e172287551ceb14c6aa3f22e82c39f1be0264e708344084f7333d0a186f56b`; it did
match all existing 815/777-word FIFO and mathematical color/depth witnesses
through the second wait before the new actual queued FIFO was captured,
without any sixth publication. It is not a substitute for the strict original
pin. Provenance and repeatable read-only capture are retained in the private
observation proof archive SHA256
`a54bc22a549e5a50dd376772f9f0e9a1bb6a5cf273c8f22651364b201bf19072`.
Separate owned predecessor witness cache provides the 13 inputs and eight
independent reference files (the new fixture does not embed outputs).
No input bytes, ELF, raw FIFO, renders, logs or protected title data are
bundled or fetched by this verifier; every input is SHA-pinned before use.

```
make test-owned-indexed-second-acquire \
  OWNED_INDEXED_WITNESS_DIR=/path/to/input \
  OWNED_INDEXED_REF_DIR=/path/to/reference
```

The new authored fixture SHA256 is
`fbb6c1197976f303458ed0a711f61a391b5e748ec1cc2d5b18c82b38f6c4eeec`.
The independent references retain the previously pinned 1280x720 RGB/depth
and both pairs of staged FP words. The new fixture and observed suffix input
remain private external test artifacts, not bundled release payloads.

The positive run checks both independent previous RGB/depth outputs and
all guarded A0/A1/Z, shader/geometry/texture/font spans, label bank, mapped
FIFO through the next real publication, CPU register state and controls
except actual PUT and exactly 12 admitted GET bytes. At 386,253 authored
PPU instructions / 16 imports, real PUT=0x3564, GET=0x294c and natural
model-limit at first suffix method 0x194/value0xfeed0000, five completed
publications and four prior indexed + two prior font callbacks. This is not
a rendered third frame or additional physical completion.

Ten separately replayed refusal controls: prefix gate off, explicit second
event omitted (slot still zero), malformed wait header/slot/value, bad first
suffix header, stale first acquire, stale backend label, stale reserved slot,
and a truncated guest PUT. All retain GET=0x2940 and active pending id1,
prior five publications, previous events and acquire, both buffers and depth.
The test verifies each deliberately perturbed pre-STW word and all other
byte snapshots remain unchanged by refusal. `OWNED_SECOND_ACQUIRE_MODES`
can select targeted replays for local diagnosis; the complete optional
target defaults to all eleven. This experiment's diagnostics do not imply
any commercial-guest compatibility, frame cadence or hardware fidelity.

## Observed release verification

Independent authored Linux release: 11/11 separate modes passed, 194,051
harness assertions (positive 17,791; gate-off 17,788; no-event 16,152;
other eight each 17,790). All had 386,253 retired /16 imports, no new
callback or complete publication. Prior authored two-epoch regression
reproduces 6,683/5,044/5,046 assertions in its three modes unmodified;
`make test-lv2` passes 13/13 C++ and 15/15 CLI. The optional target and new
owned harness compile with the project warnings plus `-Werror`.

Separate private diagnostic replay on the distinct rebuilt open sample
(not the pinned original) corroborates the exact same genuine queue hash
and next store: 5,294,503 retired /188 imports, PC0x1afb8 opcode0x913f0000,
PUT0x3564 GET0x294c, reject method0x194/value0xfeed0000, 10,143,385 checks.
Both previously backed color/depth and actual earlier queue digests match
previous independent pins. No external original binary was replaced or
admitted to the strict verifier. The four selected Linux sanitizer modes (`prefix-valid`, `prefix-gate-off`, `no-event`, and `truncated`) also pass under ASan/UBSan, 69,521 assertions total, exit zero (`-O1 -g1`, non-PIE, halt on error; leak detection disabled). The remaining seven modes are release-only observations. No calibrated timing or native Windows execution of this optional fixture is claimed.
