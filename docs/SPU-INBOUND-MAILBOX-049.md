# Explicit host-owned SPU inbound mailbox (0.49)

Primary specifications:

* [IBM Cell Broadband Engine Architecture v1.01, Oct 3 2006](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/CBEA_v1.01_3Oct2006.pdf),
  §8.6.2 p99 (inbound register writes 32-bit queue entries and RDCH reads
  them in write order), §9.5.3 p135 (channel x1D=29, count is unread
  entries, privileged initialization zero, empty read stalls, depth
  implementation-dependent).
* [IBM SPU ISA v1.2, Jan 27 2007](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
  pp247–249 (channel capacity, blocking RDCH, nonblocking RCHCNT with
  result in preferred word and other words zero).
* [IBM SPE Runtime Management API v2.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/lib/SPE_Runtime_Management_API_v2.2.pdf),
  ch7 pp64–66 (producer writes and available inbound capacity).
  This is semantic reference, not a claim of libspe2 implementation.

A deliberately bounded explicit caller-owned profile of MFC channel
environment, initially empty:

```cpp
Memory ram(64);
Spu spu;
MfcChannels channels(ram, spu, InboundMailboxProfile{4});
// Host prepares real guest program; run can return channel_wait.
auto state = channels.run(100);
// Host supplies a real caller-chosen word, only when intended:
// if (state.reason == Stop::channel_wait)
//     (void)channels.host_write_inbound(0x12345678);
// Then explicitly resume channels.run() using the same environment.
```

The host constructor chooses the model capacity 1..4; neither a
physical-console universal depth promise nor a simulated host
protocol. Invalid capacity fails; default constructor has no mailbox
and host write returns disabled. Valid profile allows host writes
between run slices: accepted appends exactly one 32-bit word, full
refuses without overwrite. Zero is a valid explicit host word, not
fabricated empty read data. Queue count/capacity are exposed to the
host. Strict provider-free CLI, raw SPU and existing scheduler/MFC
default profiles remain unchanged, no automatic host producer, no
CLI injection, and no outbound, MMIO, interrupt/event, DMA or
full PPE lifecycle changes.

* RCHCNT (opcode 0x00f), channel29 only, no reserved field bits,
  returns actual unread count without consumption, other register
  words zero. It is not accepted without the explicit profile.
* RDCH29 with configured nonempty queue removes exactly the oldest
  word and places it in preferred word, others zero.
* Configured empty RDCH29 returns new nonfault `Stop::channel_wait`
  at that instruction (channel detail29), no retirement or
  architectural changes. The host may explicitly enqueue and resume;
  waiting is neither guest exit nor success. Repeated wait with no
  input and budget zero do not consume data or alter state.
* Other RCHCNT channels, reserved bits, unsupported writes/reads and
  producer-free behavior remain as before. No arbitrary fallback
  channel counts or words.

Tests: 4/4 owned lifecycle groups, **16,384** deterministic FIFO
oracle operations over all four capacities. Actual zero/nonzero
words, count/peek, full refusal, repeated empty wait, exact resume,
FIFO order, wrap, isolated environments, invalid configuration,
unsupported channels/directions/reserved controls, default strict
boundary, full GPR/FPSCR/PC/retirement and LS/RAM checks.

## Authentic public ALU guest (not a completed protocol)

Pinned public GPLv2 RPCS3/ps3autotests revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc`, unchanged ALU SPU ELF
SHA256 `c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f`
(see [SPU-LEGACY-NAME-046.md](SPU-LEGACY-NAME-046.md)). Strict ELF policy
still rejects the historical note. Normal CLI with
`--spu-elf-legacy-name` but no configured producer still stops on
RCHCNT channel29 at PC 0x16d30, 163 instructions, opcode 0x01e00e82.
No changed default return status.

A separate host-owned diagnostic explicitly creates the bounded
empty inbound queue, without any host writes. Production loader
verified all 256 KiB local store against the original PT_LOAD
ranges, then ordinary interpreter executes genuine RCHCNT at
the old stop: 0 unread, preferred/other words zero, count unchanged,
all GPR/FPSCR/local store and retirement exact against independent
observer, negative oracle rejected. The guest reaches natural
WRCH28 at PC 0x16d80, opcode 0x21a00e02, total 183 retired,
`channel-fault`, explicit unsupported direction. No host response,
outbound data delivery, DMA, output, or guest completion. This is
a real bounded empty-queue state, not an assertion that the
original mailbox protocol or game lifecycle is implemented.

```sh
make all test-spu-inbound-mailbox-049 build/inspect_public_spu_mailbox_049
python3 tools/verify_public_spu_mailbox_049.py build/cellseed /path/spu_alu.spu.elf
```

No external ELF, SDK material, commercial game or private capture
is bundled. No frame or FPS claim.
