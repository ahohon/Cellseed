# Explicit host-owned ordinary SPU outbound mailbox (0.50)

Independent incremental patch after the inbound mailbox profile (0.49).
Primary specifications:

* [IBM Cell Broadband Engine Architecture v1.01, Oct 3 2006](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/CBEA_v1.01_3Oct2006.pdf),
  §8.6.1 p98 (outbound mailbox read by host/device), §9.5.1 p133
  (channel x1C=28, WRCH decrements free-slot count, full queue stalls,
  host read frees location; depth implementation-dependent).
* [IBM SPU ISA v1.2, Jan 27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
  pp247–250 (available channel capacity, count and WRCH), §13.7–13.8
  pp257–258 (channel operations in program order; no guarantee of
  ordering with loads/stores and no wait for external device's
  arbitrary subsequent actions).

Explicit caller-owned bounded outbound queue, independently enabled
with `MfcChannels(ram, spu, OutboundMailboxProfile{capacity})` or
combined with existing `InboundMailboxProfile` via four-argument
constructor. Chosen capacity 1..4, not a physical-console depth
promise; invalid capacity fails. Default and prior inbound-only
configurations still have no outbound queue.

* WRCH28 with a free slot enqueues exactly the 32-bit preferred
  word, in order, and retires. It consumes one capacity slot, with
  the value pending until explicit host drain. WRCH28 on a full
  queue returns nonfault `Stop::channel_wait` at that instruction,
  detail28, no retirement or architectural/queue changes. Host
  reads/drains one oldest word and thereby acknowledges it/frees
  one slot; retry after drain can proceed. There is no auto-drain,
  implicit response, data interpretation, or protocol callback.
* RCHCNT28 returns number of free outbound slots in preferred
  word, other words zero, without queue change. RCHCNT29 and
  RDCH29 keep explicit inbound semantics unchanged.
* The CBEA p133 implementation note says MFC acknowledgement
  follows external mailbox read. At this bounded architectural
  queue level the slot stays occupied until the host read; the
  implementation models free-capacity retirement and host
  acknowledgement via the drain, not hardware bus acknowledgement
  timing, interrupt delivery or pipeline internals.
* No model of the interrupt outbound mailbox (WRCH30), any
  MMIO, interrupt/event propagation, or full PPE protocol.
  Unsupported directions/reserved bits and default strict raw/CLI
  behavior remain unchanged. Single-threaded host lifecycle calls
  made only between interpreter run slices. Host draining alone
  does not enqueue inbound messages or modify guest registers/LS.

Tests: 5/5 lifecycle groups, **16,384** deterministic FIFO oracle
operations over capacities 1..4: queue full and repeated stall,
host drain frees count, retry exact ordering (no duplicates), zero
and nonzero words, preferred word only, count/free slot, wrap,
disabled profiles, isolation, invalid profile/encoding/direction,
and explicit two-way request/read/host-response/resume (no automatic
response). Full GPR/FPSCR/PC/retirement and LS/RAM checked.

## Authentic public ALU guest (not a completed protocol)

Pinned public GPLv2 RPCS3/ps3autotests revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`, unchanged ALU SPU ELF
SHA256 `c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f`
(see [SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md)). Strict ELF
policy still rejects the historical note. Normal CLI with
`--spu-elf-legacy-name` and no explicit host provider stays at
163 instructions, RCHCNT channel29 at 0x16d30. Earlier inbound-only
diagnostic remains stopped at unsupported WRCH28 at 0x16d80,
183 instructions.

The separate explicit caller diagnostic creates an empty inbound
capacity4/outbound capacity1 (zero host writes), loads the original
program through production loader (all 256 KiB independently
compared with pinned PT_LOAD mappings), and runs to genuine WRCH28
at #183, PC 0x16d80 opcode 0x21a00e02. The preferred source word
is 0x0003ccb0. Ordinary guest execution queues that word, retires
one instruction to #184, then explicitly stops on unsupported
DSYNC 0x00600000 at PC 0x16d84 (no memory-ordering claims).
Pending queue has exactly one value. Host explicitly drains that
actual value, compares against the pinned source register,
acknowledges/freeing the slot, but does **not** interpret it as a
pointer, read guest data, write a response, or advance through
the stopped DSYNC. Wrong expected word is rejected. All GPR,
FPSCR, LS, host RAM, PC/retirement checked at WRCH and refusal;
no DMA, outbound interrupt, guest output, protocol completion,
game frame or FPS.

```sh
make all test-spu-outbound-mailbox-050 build/inspect_public_spu_outbound_050
python3 tools/verify_public_spu_outbound_050.py build/cellseed /path/spu_alu.spu.elf
```

No external ELF, SDK material, commercial game or private capture
is bundled.
