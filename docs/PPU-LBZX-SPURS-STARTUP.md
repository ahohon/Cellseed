# PowerPC LBZX and original PSL1GHT SPURS startup

LBZX (primary opcode 31, XO 87) loads one byte at `(RA ? GPR[RA] : 0) + GPR[RB]`, zero-extends to 64 bits, and does not update CR/XER or the address operand. Rc=1 is reserved. Faults leave architectural state and memory unmodified. See [IBM AIX instruction documentation](https://www.ibm.com/docs/en/aix/7.3.0?topic=set-lbzx-load-byte-zero-indexed-instruction) and [Power ISA v2.04](https://wiki.raptorcs.com/w/images/6/65/PowerISA_V2.04-FINAL.Public.pdf#page=63).

Release and ASan/UBSan each pass 1,114,440 full-state/memory checks (262,400 successful vectors, 32,768 reserved encodings, 24 atomic memory faults). The existing LWAX regression passes 1,114,238 checks.

The unchanged original open PSL1GHT MIT SPURS sample (plaintext ELF SHA256 `a50b47b6376ad32d495ca58d4be3417c2c34688817822fcb373c78a06c3122d6`) now executes its natural LBZX at PC `0x17d10`, EA `0x10000389`, byte `0x31`; retirement 6055. It naturally reaches raw syscall 48 at PC `0x1067c` after 7198 retired instructions and 36 imports, with 66 genuine stdout bytes. No SPU group/task/thread or scheduler is claimed. Syscall 48 remains unhandled. The ELF is not bundled.

Observer: `build/inspect_psl1ght_spurs_startup /path/to/ELF --spu-limits-lbzx` (after the preceding explicitly enabled startup-model checkpoints).

In the merged build, `--spu-limits-fstat` deliberately retains the original pre-LBZX state as an observer budget checkpoint at PC `0x17d10`, 6,054 retired /33 imports and the exact fetched opcode, without executing LBZX. It is not an unsupported-instruction stop once architectural LBZX is present. `--spu-limits-lbzx` independently runs through LBZX to raw syscall48. The default strict loader remains unchanged.

The later same-version [128 MiB GCM IO](PSL1GHT-RSXTEST-128M-GCM-IO.md), [first original rsxtest PUT](PSL1GHT-RSXTEST-VIDEO-AVAILABILITY-FIRST-PUT.md) and [SPURS prefix](PSL1GHT-SPURS-PREFIX.md) checkpoints are separate bounded opt-ins; no instance execution or physical frame is claimed.
