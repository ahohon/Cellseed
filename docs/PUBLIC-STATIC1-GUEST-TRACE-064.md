# Original static1 guest execution and first natural blocker (0.64)

Separate opt-in diagnostic for the pinned public
[rsx_fp_static_test1.ppu.elf](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/rsx/rsx_fp_static/rsx_fp_static_test1.ppu.elf),
SHA-256 `1a7a4aea906a9fcebd7f27257784690b872acbff1c537e84842df69cd1e1341c`.
This executes the untouched original guest on Cellseed PPU with actual
imports and raw syscalls. It is not the independent synthesized shader
pair test, not a graphics frame and not a game. No external ELF is bundled.

## Earliest baseline rejection and explicit process metadata

The previous default compact CELL_LV2 loader rejects a nonempty PT_LOOS+1
process parameter header. The original static1 program carries:

- PT_LOOS+1 file offset 0x12c58 / VA=PA 0x22c58, flags 0,
  file/memory size 0x28 and alignment 8;
- 36-byte BE record: magic 0x13bcc5f6, version 0x00330000,
  SDK 0x00400001, primary priority 1001, primary stack size 0x10000,
  malloc page size 0x100000, ppc_seg zero, zero crash-data field; remaining
  four padding bytes zero.

Pinned primary [RPCS3 loader process_param_t and stack setup](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/PPUModule.cpp#L2195-L2246)
corroborate field layout and [primary stack allocation](https://github.com/RPCS3/rpcs3/blob/717274790b958e4383e6311b86243d21d65ba390/rpcs3/Emu/Cell/PPUModule.cpp#L2828-L2852).
No foreign implementation code is transplanted.

A new explicit loader option admits only this bounded nonempty record
profile; all fields, PHDR ranges/alignment, duplicate headers and the
matching readable file-backed PT_LOAD mapping are validated before
loading any guest bytes. Ordinary CLI/default profile still rejects it.
The optional stack map supports exactly 64KiB or the old 1MiB; both keep
the harness-chosen top and initial SP. Only the top 64KiB is mapped for
this diagnostic, lower addresses remain unmapped/NX and HLE range checks
use actual allocation size. The observed primary priority is recorded;
this single-thread profile does not infer a scheduler priority model.
The specified actual malloc page size is used in guest r12. Actual argv0
is the public ELF basename, with no inherited host environment.

## Verified actual natural run

One-step observer uses the existing capture-only GCM profile, no renderer,
no injected packet, no guest patch or forced process exit. Two deterministic
runs of the unmodified ELF reach the same result:

- Entry 0x1022c, TOC 0x380f8, 41 bound imports, 64KiB stack
  0xd00f1000..0xd0101000 (harness address, not PS3 location claim).
- Raw syscall 348 at 0x1a97c before retired=2829 requests 0x1200000
  (18MiB), flags 0x400. At retired=2830 it actually returns
  0xffffffff80010004 (ENOMEM) because the default modeled user arena is
  4MiB. Guest TTY later reports the failed memalign condition that
  host_addr must not be null. This is the earliest actual resource failure
  that prevents graphics; no GCM initialization occurs.
- Later natural terminal stop: unhandled raw syscall 988 at PC 0x1bc6c,
  opcode 0x44000002, retired 14672, 60 imports called, 227 TTY bytes.
  It is not mislabelled a successful guest exit. No handler is fabricated.
- No first-segment context, thus FIFO capture is empty and no draw or
  frame is claimed. The observer has a bounded read-only packet-word
  capture path if a first-segment context actually exists: verifies
  context bounds and contiguous guest↔IO mapping, separates published
  prefix from cursor data, never advances GET/PUT, follows jumps, or
  executes FIFO. It deliberately refuses unsupported capture range.

The 19 negative record/header/mapping mutations only exercise loader
failure on local in-memory copies; none executes a mutated ELF. Default
profile rejection, no partial memory/permission commit, exact stack guard,
NX, argv and stdu fault atomicity are tested. Existing stack/loader/RSX
mapping regression profiles remain unchanged.

```sh
make test-public-static1-trace STATIC1_ELF=/path/to/rsx_fp_static_test1.ppu.elf
make test-main-stack test-cell-thread test-rsx-mapped-fifo
```

The next real compatibility blocker is the bounded modeled 4MiB user
arena, not shader translation and not the final #988. Resolving the
allocation requires a separately verified opt-in larger arena and IO
mapping semantics, not bypassing guest memalign or patching its code.
