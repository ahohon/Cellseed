# Bounded synchronous-host DSYNC (0.51)

Incremental patch after explicit inbound/outbound mailbox profiles
(0.49/0.50). Primary specifications:

* [IBM SPU ISA v1.2, January 27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
  p243 DSYNC (all prior loads, stores and channel instructions
  complete before proceeding; not instruction fetch order), §13.3
  pp254–255 (consistency and serialization effects, not broadcast
  to external devices), §13.7–13.8 pp257–258 (channel operations
  program ordered; no wait for unrelated device subsequent actions).
* [IBM Cell Broadband Engine Architecture v1.01, Oct 3 2006](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/CBEA_v1.01_3Oct2006.pdf),
  §9.5.1 p133 (ordinary outbound mailbox count/free slot, host/device
  read frees location; implementation note MFC does not acknowledge
  WRCH until external processor reads mailbox).

Accept exactly DSYNC word `0x00600000` **only** within the explicit
outbound mailbox MFC host profile. All current memory loads/stores
are immediate and the only supported MFC DMA transfers, tag-mask
updates and command operations complete synchronously. An admitted
outbound word still occupies its slot until the host explicitly
drains it. At this deliberately conservative bounded profile level,
DSYNC can retire only after all such words have been explicitly
acknowledged by host drain. It neither drains them itself nor
executes an arbitrary host callback. Pending queue returns nonfault
`Stop::channel_wait` at DSYNC with detail28, zero retirement, no PC,
GPR, FPSCR, local-store, RAM or queue mutation. Retrying after
explicit drain accepts the DSYNC. There is no modeled asynchronous
MFC, memory/cache pipeline, MMIO, notification, event or interrupt
ordering guarantee and no claim that this models hardware
cycle-level acknowledgment timing. If asynchronous facilities are
added, the readiness condition must be revisited rather than
reused as proof of hardware ordering.

Unread inbound data is not a prior unfinished channel access;
it remains queued. Completed but unread tag status also remains
readable; it is not an outstanding transfer. Prior command
parameter latches and queue states are not cleared by DSYNC.
Raw SPU, default and inbound-only profiles keep DSYNC unsupported.
Nonzero reserved fields, SYNC, SYNC.C, and unmodeled instructions
remain explicitly unsupported.

Tests: 4/4 bounded synchronization lifecycle groups, 24
unsupported encodings. Real owned program executes synchronous
MFC GET, LS store, PUT and completed tag-status update before
WRCH/DSYNC. Exact LS/RAM/data and DMA counters independently checked
before repeated blocked DSYNC, then explicit host drain, resumed
DSYNC and subsequent load/tag-status read. Also checks multiple
pending outbound words (one drain not enough), unrelated inbound
queue preservation, disabled profiles and no mutation on refusal.
All GPR/FPSCR/PC/retirement and full tested LS/RAM state unchanged
where expected.

## Authentic public ALU guest (not a completed protocol)

Pinned public GPLv2 RPCS3/ps3autotests revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`, unchanged ALU SPU ELF
SHA256 `c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f`
(see [SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md)). Strict ELF
metadata policy still rejects; ordinary opt-in historical note CLI
without host provider still stops at #163 RCHCNT channel29.

A separate explicit host-owned diagnostic (inbound capacity4,
outbound capacity1, zero host writes) verifies complete loaded
LS against original PT_LOAD, runs genuine WRCH28 to prior #184
DSYNC PC0x16d84, opcode0x00600000. One actual pending outbound
word 0x0003ccb0. Three attempts to execute DSYNC wait with zero
new retirement, same PC and full state. Host explicitly drains
the opaque word (negative expected word rejected), no interpretation,
no host response. Queue empty, DSYNC now retires exactly one
instruction; next real WRCH30 at PC0x16d88, opcode0x21a00f03,
total185 retired, explicit `channel-fault` detail30. Actual
interrupt mailbox remains unsupported. Whole GPR/FPSCR/LS/RAM,
queue and retirement checked. No DMA in this original prefix,
guest output, protocol completion, frame or FPS.

```sh
make all test-spu-dsync-051 build/inspect_public_spu_dsync_051
python3 tools/verify_public_spu_dsync_051.py build/cellseed /path/spu_alu.spu.elf
make build/inspect_public_spu_outbound_050
python3 tools/verify_public_spu_outbound_050.py build/cellseed /path/spu_alu.spu.elf
```

Previous outbound diagnostic preserves its historical WRCH proof
and explicit host drain at #184 boundary without needing DSYNC to
remain unsupported. No external ELF, SDK, game or private capture
in patch.
