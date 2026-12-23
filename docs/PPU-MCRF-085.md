# PPU MCRF condition-register field copy (0.85)

Primary [IBM MCRF instruction reference](https://www.ibm.com/docs/en/aix/7.1.0?topic=set-mcrf-move-condition-register-field-instruction): primary 19, extended opcode 0, BF bits 6:8, BFA bits 11:13, reserved positions 9:10, 14:20 and 31. Copy the original four-bit source field into the destination; all other fields and XER remain unchanged. The PPU implementation uses an exact nibble snapshot, including BF=BFA, and does not invoke comparison-record helpers that inject XER.SO. Every reserved nonzero combination refuses before changing architectural state.

Direct Release and ASan/UBSan (LeakSanitizer disabled because this sandbox cannot perform its ptrace-based check): 32,768 valid field/value/alias/SO combinations and 65,472 nonzero reserved patterns, 229,248 complete PPU-state and memory checks across both one-instruction run and step paths where applicable.

The unchanged public finalized rsxtimestamp plaintext ELF (SHA256 a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4) formerly stopped at PC 0x21348 opcode 0x4e000000 after 4,130 retired/33 imports. It now executes MCRF CR4,CR0 and the observer checks the exact copied nibble/XER. The next genuine stop is unsupported raw syscall 801, PC 0x213c0, after 4,159 retired/33 imports. The guest's path is /dev_hdd0/tmp/rsxtimestamp.log, r4=0x441, r5=0xd0100950, r6=0x1a4, r7=r8=0. No FS operation is admitted here, no host filesystem access, GCM context, publication, frame, game, FPS or successful process exit. The old 0.84 observer now deliberately pauses at its exact previous 4,130-instruction milestone rather than pretending that the globally supported opcode remains unsupported; the 0.83 and 0.82 stops remain exact.

```
make test-ppu-mcrf
make test-public-psl1ght-mcrf PSL1GHT_ELF=/path/to/rsxtimestamp.elf
```
External ELF hash-gated and not bundled.
