# Explicit finite repeatable XRGB frame epochs

Optional bounded model over previously verified one/two frame diagnostics.
Capacity caller-selectable between two and four; preallocate per-frame RGB
storage, retain every accepted capture and immutable prior epoch metadata.
Prior one/two frame opt-ins and strict/default paths are unchanged and
mutually exclusive with this repeatable extension. No arbitrary game
renderer, physical presentation, vblank, IRQ or cadence is implemented.

Each epoch must originate from a complete actual guest PUT with ordered
report/clear/report/owned backend-label/terminal flip, and (after the
first) the prior actual queued wait acquire. The first registered display
set is frozen after first acceptance; subsequent active buffer must be a
distinct registered target not overlapping the previously selected color
region. Previously used nonactive buffers may legitimately be reused.
Inactive MRT placeholders remain the original first target; they are
never written. The previous active RGB must still match its archived
capture before reuse of another buffer. Validate the former completion,
guest DONE observation and reset, both timestamp reads, live local
report/label, zero reserved wait slot and exact prior queued wait.
On success only, retain immutable prior report/clear/label, completion,
sleep, timestamp counters and wait EA, and reset per-epoch witnesses
before capturing the new actual lower RGB. On refusal no partial GET,
new clear/report/label, epoch history or capture. The actual previous
image and metadata remain archived even if its underlying nonactive
buffer is later reused successfully.

Caller explicitly schedules a matching completion inside each genuine
guest PPU polling sleep; virtual time can advance only monotonically
through the explicit due event then actual guest sleep deadline. The
event performs the separately modeled reserved slot reset and logical DONE,
but no IRQ/callback/present. A subsequent status reset returns WAITING.
No busy semaphore value is invented; consumption of each actual wait is
guarded on its own completed and observed epoch, even if the reserved
slot stayed zero. Completed report ticks are logical event ordinals
(3*n-2,3*n), not physical nanoseconds. Guest timestamp getter reads the
actual committed BE64 field, calibration taint remains in every frame.
No fourth/fifth physical completion or timing/FPS promise.

Direct owned repeatability fixtures use two registered IDs 2/5, finite
capacities 3 and 4, stale slot/ID, late malformed tail, attempted
midstream rebind, predecessor refusal, explicit caller completion and
stale prior epoch event rejection. Check both raw XRGB buffers and shared
depth after final refusal, report/label state, immutable RGB archives.

On the exact public 0.61 source archive SHA256
8ba5b1a2dbe1bedfc7406d27938f48bce0fa1990d1950905373744f95367c8ea
and pinned original external rsxtimestamp ELF SHA256
a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4
the actual original produces four guest PUTs:
epoch 1 21,951/111 PUT0x10e4 buffer0 RGBfe0100 reports1/3, label1;
epoch 2 24,566/126 PUT0x11d4 buffer1 RGBfd0200 reports4/6, label2;
epoch 3 27,181/141 PUT0x12c4 buffer0 RGBfc0300 reports7/9, label3;
epoch 4 29,796/156 PUT0x13b4 buffer1 RGBfb0400 reports10/12, label4.
All four 1280x720 lower RGB captures from actual local guest backing;
all are uniform clear colors, not scene/game graphics. The observer
independently preserves each captured image even when a buffer is reused.
Caller-chosen virtual event times 104/311/518/725us, PPU wake deadlines
200/400/600/800us, are diagnostic virtual times only. Four actual guest
DONE queries and five reset calls follow. Bounded fifth flip asks for
buffer0 normally, is refused at 32,347 retired/169 imports PC0x1ff0398,
NID0xdc09357e. PUT=GET0x13b4, current0x2010149c, virtual clock800us,
WAITING. No fifth publication, game, physical FPS or 1800-frame claim.

Primary ABI/ordering sources are the same prior verified SDK sample and
independent reference: PSL1GHT pinned 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca
https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/samples/graphics/rsxtimestamp/source/main.c
and https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/Modules/cellGcmSys.cpp.
See predecessor completion event model for reserved-label reference provenance.

Run make test-xrgb-repeatable-frames and original observer
--sdk-flip-xrgb-repeatable [capture-prefix]. The finite capacity never
implies a physical refresh rate.

The advertised two-epoch limit also has a direct owned regression using
an unchanged existing multi-epoch fixture; two accepted captures are
followed by refusal of the third before changing either live target.
An optional independent artifact verification checks actual four-epoch
captures and the fifth refusal twice, comparing all 12 archival SHA-256
digests across replays:

```
make build/psl1ght_initial_tls_lwmutex
python3 tools/verify_public_rsxtimestamp_epochs.py build/psl1ght_initial_tls_lwmutex /absolute/path/rsxtimestamp.elf
```

The script checks the exact pinned public ELF size and digest before
execution and its digest afterward, uses temporary capture directories,
validates all RGB and depth bytes, compares raw X per reused physical
buffer (without calibrating it), verifies exact guest checkpoints, and
rejects missing or unexpected capture files. No output is bundled.

Separate owned logical-report fixture requests committed reports in
order 1,0,1,0 after the existing explicit completion/reset. All four
reads return the existing BE64 values 3,1,3,1, both per-index counters
reach 2, the guest exits normally, and report/padding/control/virtual
clock values are unchanged. This is coverage of the already implemented
read-only semantics, not added report indices or hardware timing.
