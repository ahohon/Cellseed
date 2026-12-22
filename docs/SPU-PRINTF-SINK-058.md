# Explicit finite 64 KiB owned printf sink

The existing 0.53 independently implemented owned service keeps its logical default capacity of 8192 bytes and its exact event ownership, format parsing, secure-send status, mailbox ordering and actual per-call byte count. A caller may explicitly choose `SpuPrintfSinkProfile::extended_64k` when constructing its owned host service, selecting a fixed logical 65536-byte capacity backed by a fixed maximum allocation. Guest input cannot select or grow this capacity. No host files, automatic drain, dropped output, synthetic byte count or implicit host service response. Admission, queue acceptance and dispatch all use the same selected capacity before committing; output never exceeds the bound.

Owned independent capacity test: two fresh explicitly attached sinks. Each writes 257 actual separately completed 255-byte records (65535 exact bytes); one refuses a subsequent 2-byte record, the other successfully fills the final single byte and refuses another byte. Both refusals leave GPR/FPSCR/PC/LS/host RAM/ordinary and IRQ queues/M state/pending event/output unchanged; DSYNC remains genuinely blocked and repeated refusal is atomic. The old 8192-byte fixture and its 4/4 lifecycle tests remain unchanged.

A distinct *caller-bounded* observer selects the extended sink and at most 1111 calls. ALU uses the strict SPU profile; FPU explicitly selects the 0.57 experimental positive NaN profile. Each actual call is checked for its complete single newline-terminated record and actual guest return count; full state checks cover complete registers/LS/host RAM/mailboxes and sticky flags. The previous default cap is still exact 138 lines/8142 bytes for both originals. An independent pinned external-reference verifier compares the actual concatenated prefix, authentic ELF and expected SHA-256, first call, negative oracle and invalid bounds. Neither expected data nor any external fixture enters the guest/formatter.

| Fixture | Completed calls | Exact prefix | Retired | Natural PC | Unsupported |
|---|---:|---:|---:|---|---|
| ALU | 882 | 52038/52038 bytes (+43896) | 117355 | 0x6e8 | 0x6800c202 ADDX r2,r4,r3 |
| FPU | 460 | 27140/27140 bytes (+18998) | 61305 | 0x408 | 0x77000107 FESD r7,r2 |

Both stop at genuine unsupported guest instructions **before** the new capacity cap. ALU ADDX inputs RA r4, RB r3 and prior RT r2 are all zero in every word; FPU source r2={ffffffff,ffffffff,ff800000,ff800000}, a negative quiet NaN mixed with negative infinity. This remains deliberately outside all previous selected FESD policies. FPU's actual 200 positive noncanonical FESD instructions including 28 signaling instances are checked for the explicit policy's full-state changes. Unsupported stop retry retires zero, no new output or mailbox response. No guest exit, no full diagnostic, no physical PS3 FPSCR measurement or game execution claim.

```
make test-spu-printf-event-053 test-spu-printf-sink-058 build/inspect_public_spu_printf_sink_058 build/inspect_public_spu_printf_events_054 build/inspect_public_spu_fesd_snan_057
python tools/verify_public_spu_printf_sink_058.py build/inspect_public_spu_printf_sink_058 build/inspect_public_spu_printf_events_054 alu /path/to/spu_alu.spu.elf /path/to/_spu_alu.expected
python tools/verify_public_spu_printf_sink_058.py build/inspect_public_spu_printf_sink_058 build/inspect_public_spu_fesd_snan_057 fpu /path/to/spu_fpu.spu.elf /path/to/_spu_fpu.expected
```
