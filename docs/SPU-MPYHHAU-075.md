# SPU MPYHHAU: unsigned multiply high high and add

Primary source: IBM *SPU Instruction Set Architecture*, v1.2 (27 January
2007), page 82 (required v1.0, RR encoding 01101001110).
https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=82

For each word independently, multiply the unsigned high 16 bits of RA
and RB, add the entire original RT word modulo 2^32, and commit all
four resulting words together. Input lower halves do not participate in
the product. Register aliases use pre-instruction state; no FPSCR or
local-store effect. Independent 64-bit division/multiplication/modulus
oracle covers 176,384 four-lane vectors: every high half in both source
roles, unsigned edge pairs, ignored low halves, full old-RT wraparound,
every register identity and all alias partitions, random values, complete
GPR/FPSCR/PC/LS state for step/run and zero-budget refusal. Prior signed
and unsigned high multiply suites retain their counts; newly supported
0x34e negative was replaced with still-unimplemented adjacent 0x34f.

Unchanged pinned public ALU ELF produced 50,715 complete records and
3,223,710 exact bytes against both pinned current and historical PS3-derived
references (+9,261 records / 592,704 bytes). All 9,261 actual MPYHHAU
witnesses independently checked full registers, LS, FPSCR and host mailbox
state without using expected program output. There are 24 settled explicit
drains totaling 3,146,014 bytes, 77,696 committed tail bytes. Natural next
unsupported instruction 0x1d000102 at PC 0x22a0, after 7,804,987 retired,
before the fixed 4MiB cumulative cap. Aggregate SHA256
cfaa3fb991cc6a78a217199fbed17fbcb3cb29fab5478606a40369af8d916000.
No guest exit, actual PS3 frame, commercial game or FPS result.

Prior 0.74 prefix remains 41,454 records/2,631,006 bytes, its current
explicit caller replay stops at PC 0x16d98 after 6,361,140 retired rather
than the previous natural 0x20e8 refusal. Its aggregate sha256 remains
ae6787ddbc551c5a9c251c995608f6b9017820128196b8de75deacbdaa282ed2.
Earlier fixed capacities, strict/default CLI, explicit observer and source
ownership remain unchanged. No external executable or expected data bundled.

```sh
make test-spu-mpyhhau-075
make build/inspect_public_spu_mpyhhau_075
python3 -B tools/verify_public_spu_mpyhhau_075.py build/inspect_public_spu_mpyhhau_075 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```

With AHI 0.76 present, the historical 50,715-record prefix verifier now
uses an explicit caller limit at PC 0x16d98 (7,804,911 retired). Output,
settled drains, aggregate SHA and all MPYHHAU witnesses are unchanged.
The prior natural unsupported-instruction stop is historical.
