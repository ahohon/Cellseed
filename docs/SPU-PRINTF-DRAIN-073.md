# Explicit fixed 4 MiB cumulative SPU printf observer

All existing caller-owned 8 KiB, 64 KiB, 256 KiB and 1/2 MiB cumulative
profiles remain unchanged. A new named opt-in
`SpuPrintfSinkProfile::drainable_256k_4m` retains one fixed 256 KiB allocation
and existing explicit settled-host drain semantics, but permits 4 MiB
cumulative produced bytes. No guest can change this cap; no automatic drain,
host file IO, dynamic buffer growth or change to the ordinary CLI.

The separate `inspect_public_spu_printf_drain_073` program shares prior
full-state observer execution and independent arithmetic witnesses under
a different fixed capacity profile and bounded maximum 72,000 call count.
All previous observers retain their existing caps and controls. The owned
test exercises exact 4 MiB capacity and near-cap atomic refusal, fixed
256 KiB current sink, settled drains, duplicate ownership, pending mailbox,
insufficient destination and wrong-state controls. Prior default/64KiB/
256KiB/1MiB/2MiB tests retain exact earlier expected outputs.

Unchanged pinned original public ALU completes 41,013 newline records /
2,604,987 bytes, exact to both independently pinned modern and 2014
PS3-derived reference streams (+7,935 records and +507,840 bytes relative
to the 2MiB observer). All9,261 MPYHHA arithmetic cases are now completed
and independently checked. 19 settled explicit drains total 2,490,555
bytes; actual retained tail contains 114,432 bytes. The next actual
unsupported instruction is 0x79c08182 at PC0x1e84 after 6,302,638 retired
instructions, before 4MiB capacity. This is the natural MPYHHU blocker;
no guest exit or complete diagnostic claim. The earlier 072 natural 2MiB
cap refusal and 071/070/069 explicit caller history and 068 natural 1MiB
bound remain unchanged.

The external Python verifier compares concrete actual output to pinned
references independently, including per-chunk and aggregate byte identity,
input hashes, one-call/invalid cap checks and a deliberately corrupted
concrete-record negative test. Neither guest executable nor references
are bundled.

```sh
make test-spu-printf-drain-073
make build/inspect_public_spu_printf_drain_073
python3 -B tools/verify_public_spu_printf_drain_073.py     build/inspect_public_spu_printf_drain_073 alu /path/to/ALU.elf     /path/to/modern.expected /path/to/historical.expected
```

Actual aggregate SHA-256:
`33c836f196b8d6f0f1748b7ea751338ef54ff6729edd94b65a705b668e5105a5`.
Only the trusted diagnostic's fixed opt-in capacity changes; no new
instruction, game execution or unbounded output claim.
