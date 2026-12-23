# Explicit fixed 2 MiB cumulative SPU printf observer

The existing caller-owned 8 KiB, 64 KiB, 256 KiB and 1 MiB cumulative
profiles remain unchanged. A new named opt-in
`SpuPrintfSinkProfile::drainable_256k_2m` retains one fixed 256 KiB allocation
and the existing explicit settled-host drain semantics, but permits 2 MiB
cumulative produced bytes. No guest can change this cap; no automatic drain,
host file IO, dynamic buffer growth or change to the ordinary CLI.

The separate `inspect_public_spu_printf_drain_069` program shares the exact
068 full-state observer execution path with a different fixed profile and
a bounded 36,000-call maximum. The original 068 program remains the
1 MiB/18,000-call diagnostic. All older cap/lifetime controls are retained.
The owned 2 MiB test exercises clipping, exact cap and near-cap atomic refusal
with the same fixed allocation, settled drains, duplicate ownership, pending
mailbox, insufficient destination and wrong-state controls. The 1 MiB case
continues to require its previous exact cap and byte behavior.

Unmodified pinned original public ALU (122,932 bytes) genuinely completes
30,870 newline records / 1,960,245 bytes, exact to both independently pinned
modern and 2014 PS3-derived reference streams. This is +14,349 records and
+911,721 bytes versus the 068 observer. 14 explicit settled drains consume
1,835,154 bytes; the actual retained tail contains 125,091 bytes. The next
actual unsupported opcode is 0x78e08182 at PC 0x1804 after 4,741,660 retired
instructions, before the 2 MiB cap; all its inspected operands are zero.
The observer repeats the natural stop and validates unchanged state rather
than returning fake success. No guest exit or full test completion.

The external Python verifier compares concrete actual output to the pinned
references independently, including per-chunk and aggregate byte identity,
input hashes, one-call/invalid cap checks and a deliberately corrupted
concrete-record negative test. Neither guest executable nor references
are bundled.

```sh
make test-spu-printf-drain-069
make build/inspect_public_spu_printf_drain_069
python3 -B tools/verify_public_spu_printf_drain_069.py     build/inspect_public_spu_printf_drain_069 alu /path/to/ALU.elf     /path/to/modern.expected /path/to/historical.expected
```

Actual aggregate SHA-256:
`15df844be63d47161582b1aa3a403355ced29b002e2c1dbab7793d3fd4eaf338`.
This output-cap profile changes only trusted diagnostic capacity; it makes
no claim about new SPU hardware instruction semantics or game execution.
