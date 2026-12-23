# Original-module graphics exception handler registration

An explicit registration-only profile admits cellGcmSys:0xd01b570d
gcmSetGraphicsHandlerEx. The pinned public SDK documents graphics callback
registration and NULL cancellation; its wrapper takes an opd32 pointer and
passes the original OPD64+16 via __get_opd32. The original two BE64 pointers
must match the following two BE32 words. Authentic paired descriptors are
captured opt-in at finalized ELF binding, only in validated non-executable
readable file data with executable target and TOC−0x8000 anchor in the
same original data load. A bounded candidate snapshot (65536 max, overflow
refuses this callback profile) preserves the original pointer values.
Live descriptor, OPD pair, code fetch and readable anchor are revalidated
on registration. No arbitrary runtime descriptor construction, initial
loader r2 inference, host callback address, callback invocation, exceptions,
IRQ events, vblank, flip or automatic FIFO publication.

Sources:
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/rsx/gcm_sys.h
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/libgcm_sys/gcm_wrapper.c
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/include/ppu-asm.h
- https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/sprx/libgcm_sys/exports.h

Reference RPCS3's cellGcmSetGraphicsHandler remains TODO; no event delivery
semantics are inferred from it. The bounded singleton registration metadata
supports validated replacement and explicit NULL cancellation, void return
preserving guest registers, and clearing on process exit. Invalid OPD,
mutated pair/TOC/entry even if internally matching, bad pointer, foreign
owner/TLS, absent context or disabled profile do not change state.

The unchanged pinned plaintext open rsxtimestamp ELF (separately supplied;
SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4)
naturally registers OPD32 0x50668, entry0x1074c, TOC0x5dc00 after 13,787
instructions. Preceding OPD64 agrees exactly; the TOC anchor0x55c00 and OPD
lie in original non-executable PF_RW file segment 0x50000..0x565b0.
The import slot's own r2 is zero, not the application TOC. The guest then
writes and appends its second real 60-byte display announcement, retaining
119 cumulative exactly equal private stdout and RAMFS log bytes.
The statement "running 1800 frames" is the sample's intention, not any
measured or completed frame. Actual first main-loop boundary:
ioPadGetInfo, sys_io NID0x3aaad464, old padInfo output0xd0100b30,
PC0x1ff0708, retired19,715 /108 attempted import calls. The complete
648-byte structure is left untouched on unhandled import.
Context remains initialized, accepted FIFO publications zero, no physical
frame or game execution. No new production logging or input behavior.

Run `make test-public-psl1ght-rsxtimestamp-gcm-graphics PSL1GHT_ELF=/path/to/rsxtimestamp.elf`.
The previous `--gcm-label` profile retains its graphics registration stop.
