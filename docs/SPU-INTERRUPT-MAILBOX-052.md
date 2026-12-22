# Explicit host-owned interrupt-mailbox Class 2 M state (0.52)

Independent bounded increment after ordinary mailbox profiles and
DSYNC. Primary [IBM Cell Broadband Engine Architecture v1.01, Oct 3
2006](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/CBEA_v1.01_3Oct2006.pdf):
§9.5.2 p134 (WRCH30 / free count / full wait, interrupt source),
§15.12 p231 (privileged host read/drain), §21.5.3 p268
(Class2 M status level source when interrupt outbound queue nonempty),
§21.6 p270 (mask gates eligible interrupts), §21.7 p273 (sticky status,
nondestructive read, W1C, one packet per class/status-store epoch and
eligible reissue), §21.7.3 p276 (Class2 M bit). [IBM SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf)
pp247–250 channel capacity and blocking access.

An explicitly selected caller-owned privileged
`InterruptMailboxProfile{capacity}` (host-chosen 1..4 slots, not a
physical-console depth promise) may be used independently or with
existing inbound/outbound profiles. Initial queue empty, M mask/status
clear, request count zero (explicit owned-profile initialization, not
a physical reset promise). Default, ordinary-only and prior profiles
remain unchanged. No CLI host data/interrupt injection or hidden
producer.

* RCHCNT30 reports free slots and zeros remaining register words;
  WRCH30 with free slot admits actual preferred word in FIFO order.
  Full waits at same PC, channel30 detail, zero retirement and no
  guest/queue change. Explicit privileged host drain returns oldest
  word and frees slot. Drain never interprets data or generates a
  guest response.
* A nonempty interrupt queue sets sticky Class2 M status even if
  masked. Host status read nondestructive; setting mask gates an
  eligible request when M is set and no request yet recorded this
  status-store epoch. A status store opens a new epoch; W1C M clears
  status if level inactive, nonempty queue level reasserts M. A zero
  bit store retains status and opens epoch as specified. Draining
  alone does **not** clear M; explicit privileged W1C and empty level
  does. Mask off prevents new eligible requests, enabling with
  sticky M may record one. Host state exposes mask/status, whether
  eligible request recorded this epoch, monotonic request counter
  (saturates rather than wraps). This is an isolated M-only,
  host-visible request-state model of the CBEA eligibility rule,
  **not** packet delivery, CPU/PPE interrupt servicing, routing,
  priority, bus timing or physical MMIO. No other class2 sources
  accepted; concurrent set/clear timing unmodeled, serialized host
  operations between guest run slices.
* Explicit synchronous-host DSYNC now also waits on admitted
  interrupt mailbox words until host drain, without waiting for
  unrelated external interrupt servicing/W1C. Ordinary pending
  outbound selected first; detail30 if interrupt pending alone.
  No new memory/DMA ordering claim.
* SPU event mask/read and interrupt-mailbox-available event delivery
  to SPU, other event sources, privileged register bus mapping and
  full hardware interrupt lifecycle are **not modeled**. Those
  interfaces remain explicit unsupported; no implied full CBEA.
  The bounded M status, mask, epoch and drain are host-only state,
  not fabricated register responses or controller/PPE interrupts.

Owned independent tests: 5/5 lifecycle groups, **16,384** deterministic
FIFO/M-mask/W1C/request oracle operations across four capacities.
Masked admission, enabling a pending source, one request per epoch,
mask changes without duplicate, W1C while queue full reassertion,
write-zero no clear/new epoch, drain vs sticky status, W1C after
empty, explicit zero/nonzero FIFO words, full stall/retry, reserved/
invalid directions and disabled controls, isolated instances, and
combined DSYNC ordinary/interrupt drain + RDCH29 still waits without
host response. Full GPR/FPSCR/PC/retirement and LS/RAM checked.
No packet/PPE delivery is asserted.

## Genuine unchanged public ALU guest (still blocked)

Pinned public GPLv2 RPCS3/ps3autotests revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`, unchanged ALU SPU ELF
SHA256 `c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f`
(see [SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md)). Strict ELF policy
still rejects historical note; ordinary opt-in metadata CLI without
explicit host provider still stops at #163 RCHCNT29.

The separate explicit host-owned diagnostic creates empty ordinary
and privileged queues, zero host writes. Earlier genuine ordinary
WRCH28 word 0x0003ccb0 drains, DSYNC resumes. After #185 at PC0x16d88
genuine WRCH30 opcode 0x21a00f03 admits actual preferred word
`0x01000000`. Initially masked M status set, request count 0.
Host explicitly enables M mask, one eligible request epoch recorded,
no external IRQ delivery. Guest reaches natural RDCH29 at PC0x16d8c
opcode 0x01a00e83, after 186 retired, and waits with zero further
retirement. Host explicitly privileged-drains exact word 0x01000000
and W1C clears M (queue empty), no host writes/response, no pointer
or protocol interpretation. Guest retry still waits at same RDCH29.
Independent full-state proof includes pinned initial LS from actual
PT_LOAD ranges, all GPR/FPSCR/PC/retire and whole LS/RAM around
WRCH30/drains/wait, exact queue/status/mask/epoch, deliberately
incorrect expected word rejected. No delivered IRQ, DMA, output,
guest exit, frame or FPS.

```sh
make all test-spu-interrupt-mailbox-052 build/inspect_public_spu_interrupt_052
python3 tools/verify_public_spu_interrupt_052.py build/cellseed /path/spu_alu.spu.elf
```

Previous DSYNC host diagnostic is still valid under its original
ordinary-only profile (WRCH30 unmodeled there). No external ELF,
SDK, console content or proprietary material in patch.
