# Bounded sequential SPU printf event observer

This opt-in observer builds on the 0.53 independently implemented owned service. No core emulation or formatter behavior is changed. The caller sets a maximum of 1–139 calls, with the existing 8192-byte private sink and one owned event queue. The original guest is allowed to run only to each verified explicit mailbox boundary, never supplied expected output or a synthetic guest exit. A natural instruction refusal or sink capacity stop is preserved. No general PPE/LV2 lifecycle, interrupt delivery, arbitrary I/O, or actual game execution.

For each service invocation, the observer verifies full guest registers, FPSCR, local store, host RAM, actual mailbox state, exact queue identity and M request epoch. The previous output prefix must remain unmodified; every actual call is checked for its single 59-byte newline-terminated record, after dispatch and before the guest return is inspected. It explicitly advances DSYNC, sends the genuine secure event, consumes actual zero status, dispatches the formatter output and reads its actual per-call byte count through RDCH. The signed/hex conversions and LS validation remain the narrow 0.53 definitions. Reaching the caller's limit pauses immediately after the final actual second RDCH. No next call is serviced.

The pinned [ps3autotests revision b5cff063354cbfaa8027621f39561e4a2a1543dc](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc) original ELF and reference files are separately acquired and authenticated by SHA-256, never bundled. The independent Python verifier compares the exact concatenated first N expected lines with actual emitted bytes; no expected data goes to the observer/guest. It checks the original 0.53 one-call observer remains unchanged, incorrect external oracle, and six invalid call bounds.

| Fixture | Caller bound | Completed calls | Exact reference prefix | Retired | PC | Boundary |
|---|---:|---:|---:|---:|---|---|
| ALU | 1 | 1 | 59/59 bytes | 189 | 0x16d98 | Caller limit |
| ALU | 32 | 32 | 1888/1888 bytes | 4299 | 0x16d98 | Caller limit |
| ALU | 139 | 138 | 8142/8142 bytes | 18508 | 0x16d84 | Sink capacity |
| FPU | 1 | 1 | 59/59 bytes | 280 | 0x41d8 | Caller limit |
| FPU | 32 or 139 | 18 | 1062/1062 bytes | 2601 | 0x408 | Unsupported FESD |

ALU's 139th call cannot fit its next actual 59-byte record. The refusal is tested twice; the ordinary word remains queued, DSYNC stays blocked at channel 28, and no new output or mailbox response appears. The entire register/LS/host RAM/FPSCR state and M epoch remain intact. FPU reaches opcode 0x77000107 (FESD r7,r2) with r2={7fffffff,7fffffff,00000000,00000000}. This positive noncanonical NaN is deliberately outside the currently proven FESD subset. Retrying the same unsupported instruction retires zero and leaves full state/results/queues unchanged. No later expected line is injected or assumed.

Build:
```
make build/inspect_public_spu_printf_event_053 build/inspect_public_spu_printf_events_054
python tools/verify_public_spu_printf_events_054.py build/inspect_public_spu_printf_events_054 build/inspect_public_spu_printf_event_053 alu /path/to/spu_alu.spu.elf /path/to/_spu_alu.expected
python tools/verify_public_spu_printf_events_054.py build/inspect_public_spu_printf_events_054 build/inspect_public_spu_printf_event_053 fpu /path/to/spu_fpu.spu.elf /path/to/_spu_fpu.expected
```

These are exact bounded prefixes of original public diagnostics, not the full tests. The default CLI and the previous 0.52/0.53 profiles remain unchanged.
