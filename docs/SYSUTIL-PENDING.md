# Explicit sysutil pending queue (delta 0.30)

Opt-in `--lv2-cell-page-gcm-sysutil-poll` extends the 0.29 actual four-slot
registration model with a bounded 16-command pending queue. Previous
profiles continue to reject CheckCallback. There is no automatic command
producer, host event source, callback dispatch, IRQ, flip or frame.

ABI references: [PSL1GHT sysutil public header](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/include/sysutil/sysutil.h)
documents sysUtilCheckCallback as a poll that invokes registered callbacks
for events, not as an unconditional success. The
[RPCS3 Cell sysutil implementation](https://raw.githubusercontent.com/RPCS3/rpcs3/master/rpcs3/Emu/Cell/Modules/cellSysutil.cpp)
checks pending callbacks and returns CELL_OK after the queue is empty.
[PSL1GHT exports](https://raw.githubusercontent.com/ps3dev/PSL1GHT/master/ppu/sprx/libsysutil/exports.h)
identify 0x189a74da. This bounded profile implements **only empty polling**.
Each command has explicit status and parameter. In-process producer seam is
available for future actual event sources and independent tests, not via CLI
or automatic synthetic events. Reject full queue without modifying it.
Nonempty poll stops model-limit before acknowledging, discarding, calling
or altering any command, even when a valid callback is installed. No claim
of a complete system-event implementation.

Tests:
* make test-sysutil-pending: compact generated guest registers callbacks and
  polls twice with nonzero r3 sentinel: both empty polls return zero, 161
  retired instructions, exit0. Prior profile stops as unsupported.
* C++ independent test runs actual guest to CheckCallback, explicitly
  enqueues 16 synthetic **test-only** commands, checks full queue refusal,
  nonempty poll model-limit, no register/registration changes, all commands
  and ordering preserved, no dispatch, and terminal repeat no retirement.
  177 checks. No executable guest can enqueue an arbitrary host event.
* make test-public-unpublished-fifo PRIMITIVES_ELF=/path/to/primitives.ppu.elf
  on the separately tested newer FPU PPU core; this GCM patch does not contain
  any PPU changes. Original pinned ELF naturally proceeds from CheckCallback
  (#15971) to cellGcmResetFlipStatus (#18470, 40 imports).
  A read-only observer verifies the actual guest-drafted FIFO at that stop:
  0x30101000..0x3010154c, 1356 bytes, 109 packet headers; PUT=GET=0x1000.
  It decodes only existing guest memory, not a forced publication: starts
  0x00040324 / 0x01010101, 0x00040370 / 0; VP program 0x00500b80 (20 words)
  at EA0x30101094, constants 0x00441efc (17 words) at EA0x301010f8, start
  constant 0x100. Vertex array attributes 0 and 3 configured. No FIFO
  consumption, draw, host display, or complete flip is asserted.
  The external ELF and local private diagnostic memory capture are not
  bundled. The observer log is a diagnostic reading, not GPU output.
