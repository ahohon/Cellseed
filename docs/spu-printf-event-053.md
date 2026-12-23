# Opt-in owned SPU printf port 1 event model

This independent diagnostic service is not linked into the normal emulator. It does not implement a PPE process, LV2 queue syscall, real interrupt delivery, arbitrary I/O, arbitrary guest formats, or a full SPU diagnostic. The caller explicitly owns the SPU, the matching mailbox channel object, and the logical thread and queue identities; the exclusive one-slot queue attachment must be explicit, nonzero and port 1. The ordinary and privileged mailboxes are both bounded.

## Evidence and limits

PSL1GHT revision [73747b70d887c6279cc890b32bc0cc77ffcc748d](https://github.com/ps3dev/PSL1GHT/tree/73747b70d887c6279cc890b32bc0cc77ffcc748d) (MIT license reviewed; no source code copied) documents the ABI:
* [spu_call_event_va_arg.S](https://github.com/ps3dev/PSL1GHT/blob/73747b70d887c6279cc890b32bc0cc77ffcc748d/spu/libsputhread/spu_call_event_va_arg.S) saves r4–r19 in sixteen 16-byte slots before SP, publishes the argument address to the ordinary mailbox, orders with DSYNC, sends the interrupt word, reads status and, on zero, reads a second response.
* [spu_event.h](https://github.com/ps3dev/PSL1GHT/blob/73747b70d887c6279cc890b32bc0cc77ffcc748d/spu/include/sys/spu_event.h) defines secure-send port/data packing and success=0; [spu_thread_send_event.c](https://github.com/ps3dev/PSL1GHT/blob/73747b70d887c6279cc890b32bc0cc77ffcc748d/spu/libsputhread/spu_thread_send_event.c) reads the inbound status after actual transmission.
* [spu_printf.h](https://github.com/ps3dev/PSL1GHT/blob/73747b70d887c6279cc890b32bc0cc77ffcc748d/spu/include/sys/spu_printf.h) selects the port 1 printf convention; [ppu/include/sys/spu.h](https://github.com/ps3dev/PSL1GHT/blob/73747b70d887c6279cc890b32bc0cc77ffcc748d/ppu/include/sys/spu.h) defines the user event key, thread event connection and LS/mailbox operations.
* [spu_printf_wrapper.c](https://github.com/ps3dev/PSL1GHT/blob/73747b70d887c6279cc890b32bc0cc77ffcc748d/ppu/sprx/liblv2/spu_printf_wrapper.c) attaches an event queue, requests the handler by thread ID and LS address, and sends the actual formatter return count via inbound mailbox; [spu_thread_printf.c](https://github.com/ps3dev/PSL1GHT/blob/73747b70d887c6279cc890b32bc0cc77ffcc748d/ppu/sprx/liblv2/spu_thread_printf.c) reads the format pointer and varargs in 16-byte slots directly through privileged LS access.

The original ALU/FPU ELF assembly at DSYNC through second RDCH is byte-identical across those fixtures: 00600000 21a00f03 01a00e83 21000103 01a00e83. This is the verified positive path, not an implementation of other event calls/errors. The owner performs three discrete operations:
1. Validate attachment, ordinary queue and exact sequence, SP-relative aligned complete 256-byte record, bounded NUL-terminated LS format, actual preferred u32 arguments, capacity. Stage bounded output, snapshot record and format, drain the ordinary word to permit the already supported synchronous DSYNC. No event, output or response yet.
2. Resume guest to actual status RDCH. Validate command, matching snapshots and masked pending M request; accept a real owned event into the one-slot queue, acknowledge M, provide secure success status 0. No handler output yet.
3. Guest consumes status and retires branch. Validate second RDCH and pending owned event and unchanged LS; dispatch the staged exact output in the private byte sink and queue actual byte count. Guest explicitly consumes that count. No automatic guest execution or external side effects.

Only ASCII printable literals/LF, %% and exact %02d/%08x preferred-word conversions are supported; format at most 255 characters before NUL, at most 15 arguments, output capacity 8192 bytes. No host format-string dispatch or arbitrary guest pointers beyond checked LS record/format. Unsupported malformed/changed/unowned or insufficient-capacity stages refuse before new output/response at that stage. An accepted secure status is an earlier committed real queue action, not rolled back if later dispatch refuses. Caller must preserve single-threaded lifetime and ownership; explicitly abandoned outstanding work is not automatically completed.

## Reproduction

make test-spu-printf-event-053 build/inspect_public_spu_printf_event_053

The public originals and references must be separately obtained at ps3autotests revision [b5cff063354cbfaa8027621f39561e4a2a1543dc](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc). The verifier authenticates both input ELF and public expected text by SHA-256, executes the observer on the unchanged ELF only, and independently compares the first line. No reference content goes to the guest or formatter. ALU: 189 retired, PC 0x16d98; FPU: 280 retired, PC 0x41d8; actual second RDCH produces 59 in both, exact 59/59 bytes against the first reference line. Full register/LS/RAM and flag checks; negative oracle. No full guest diagnostic, PPE runtime, or gameplay claim. Provider-free CLI unchanged, legacy note policy still independently opt-in.

Version 0.77 adds only exact bare `%d` signed preferred-word conversion to
this bounded grammar. Original `%02d`, `%08x`, `%%`, ownership, stages,
argument and format limits, and fixed capacity remain unchanged.
