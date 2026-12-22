# Explicit finite 256 KiB owned printf sink

The existing strict owner attachment, queue lifecycle, checked formatter, secure-send status, actual per-call byte count and default 8192-byte logical limit are unchanged. The 0.58 separate 65536-byte selection remains. A third explicit caller-selected `SpuPrintfSinkProfile::extended_256k` enables a fixed 262144-byte sink; one bounded nothrow heap allocation at construction uses exactly the selected capacity. Allocation failure prevents attachment; never resized and no guest-controlled capacity, guest host-file access, automatic drain, discarded output, or synthetic response. Moving storage from fixed stack array to bounded heap also avoids large stack pressure on multiple owned hosts.

Independent owned tests retain old 4/4 lifecycle results and 8192/65536 boundaries. Two separate 256 KiB fixtures each perform 1028 actual successful 255-byte records, 262140 bytes. One refuses a pending five-byte record; the other fits exactly the remaining four bytes (262144) and refuses the next one-byte record. Full GPR/FPSCR/PC/LS/host RAM/queue/M/output snapshots and repeated waiting DSYNC prove atomic no-capacity behavior without altering pending input. The prior 64 KiB cap still passes exact fill/refusal.

Separate caller-bounded observer allows at most 4444 calls. ALU explicitly selects the 0.60 experimental ADDX LSB-only profile, FPU explicitly selects 0.63 all-NaN FESD model. Every actual printf record is checked as one newline-terminated complete output; length derived from actual staged output and returned to guest, not reference text. Every owned stage preserves required complete GPR/FPSCR/LS/host RAM/mailbox state; full LS is checked with exact aligned fetch32 across all 256 KiB. Actual policy ADDX/FESD instantiations independently witnessed; no automatic host execution.

| Fixture | Prior 64 KiB calls | New complete calls | Exact reference prefix | Retired | Natural PC |
|---|---:|---:|---:|---:|---|
| ALU | 1092 | 4164 | 262086/262086 (+196608) | 629058 | 0x16d84 DSYNC |
| FPU | 1110 | 4209 | 262116/262116 (+196626) | 622861 | 0x41c4 DSYNC |

Both reach the *actual* selected 256 KiB capacity boundary before encountering a later unsupported instruction. Next record does not fit, repeated refusal is atomic, no response, no further output. ALU checks 3283 real ADDX instances including 2969 reserved-upper-bit old carries in explicitly selected experimental profile. FPU checks 1880 actual FESD policy instances including 286 signaling, 378 negative noncanonical quiet payload, 184 negative sign-only canonical and 88 negative signaling; architecture-permitted model, no physical FPSCR measurement.

Independent verifier authenticates both unchanged original ELFs and modern/historical April 2014 public references and compares the entire actual emitted prefix against both. Previous explicit 64 KiB cap, one-call witness, negative oracle and invalid bounds independently checked. No full guest diagnostic, PPE runtime, guest exit, new unsupported opcode beyond finite cap, or gameplay claim. No external files/reference bytes bundled or passed to runtime.

```
make test-spu-printf-event-053 test-spu-printf-sink-058 test-spu-printf-sink-064 build/inspect_public_spu_printf_sink_064 build/inspect_public_spu_addx_carry_060 build/inspect_public_spu_fesd_negative_snan_063
python tools/verify_public_spu_printf_sink_064.py build/inspect_public_spu_printf_sink_064 build/inspect_public_spu_addx_carry_060 alu /path/to/spu_alu.spu.elf /path/to/_spu_alu.expected /path/to/2014-original-alu.expected
python tools/verify_public_spu_printf_sink_064.py build/inspect_public_spu_printf_sink_064 build/inspect_public_spu_fesd_negative_snan_063 fpu /path/to/spu_fpu.spu.elf /path/to/_spu_fpu.expected /path/to/2014-original-fpu.expected
```
