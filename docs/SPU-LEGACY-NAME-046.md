# Opt-in legacy SPUNAME ELF metadata and ROTQBY (0.46)

The standalone `--spu-elf FILE [budget]` loader remains the existing strict
static plaintext SPU ELF32 profile. An additional explicit command
`--spu-elf-legacy-name FILE [budget]` permits one historical, observed note
layout in addition to the strict GNU layout. This is a conservative compatibility
assumption from public historical ELF data, **not** a claim of full
SPU ABI, SDK or PS3 runtime support.

The newly accepted layout is:

* Exactly one non-allocated SHT_NOTE, zero address and flags, no linkage or
  entry size, alignment 16 bytes, offset aligned; exact owner `SPUNAME\0`,
  namesz 8, type 1, descsz 32, total 52 bytes.
* Exactly 32 printable ASCII bytes (0x20 through 0x7e), no embedded or trailing
  zero, no padding. The descriptor is opaque metadata. It is not opened,
  copied into guest local store, interpreted, or used in a host path.
* Exactly one matching read-only PT_NOTE, zero addresses, alignment 16,
  p_filesz = p_memsz = 52. This observed legacy memory size does not map
  the note to local store. The existing GNU layout still needs p_memsz = 0.
* Must not overlap loadable file bytes, ELF header or the program/section
  tables. All previous file, LS size, alignment, unsupported-section/type,
  overlap, and executable-entry checks still apply before any LS writes.

Reference for the modern GNU note/ELF profile: [SPU ABI 1.9](https://ps3linux.net/ps3-filez/cellsdk-docs/3.1/standards/SPU_ABI-Specification_1.9.pdf),
sections 3.2, 3.4 and 4.1 (see existing [SPU-ELF.md](SPU-ELF.md)).
The fixed32 nonterminated variant is treated as an observed compatibility
profile, not inferred modern ABI semantics. Malformed notes fail closed.

## ROTQBY

[IBM SPU ISA v1.2, page 131](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf):
register-register opcode 0x1dc, left byte rotation of all 16 bytes in RA by
the low four bits of the preferred word RB (0..15). The count and full
source result are obtained before destination assignment (aliases safe).
No flags, other registers, or LS modified. Unsupported neighboring ROTQBYBI
(opcode 0x1cc) still rejects without changing state.

Tests exercise 1,280 distinct full-state cases, both step and bounded run;
every low nibble, nonpreferred words, high bits, all alias classes, seeded
FPSCR, other GPRs and test LS. Original immediate ROTQBYI and 27,713
insertion-control tests retained. Loader tests add 8/8 unit groups and 5/5
CLI checks, including exact positive LS image and fail-closed malformed note,
strict rejection and actual owned-guest output through the opt-in CLI.

## Original public input diagnostic (not a completed guest)

The two GPLv2 public RPCS3/ps3autotests fixtures at revision
`b5cff063354cbfaa8027621f39561e4a2a1543dc` are linked and tested separately,
never distributed with Cellseed. Both contain the exact non-loaded note
structure above. Each one remains rejected by the strict loader. The opt-in
production loader starts from its original ELF entry with no injected
startup values or patched code.

| Input | SHA-256 | Loader-only baseline | New natural stop |
|---|---|---|---|
| [spu_alu.spu.elf](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/spu_alu/spu_alu.spu.elf), 122932 bytes | c8b13f9c0d525f53f34589b24cef267e93b6c37fc7676096a3690236c812da2f | 72 instructions, ROTQBY at 0x1b0 | 127 instructions, 0x28c opcode 0x19008182 |
| [spu_fpu.spu.elf](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/cpu/spu_fpu/spu_fpu.spu.elf), 30260 bytes | 3e8ebef5c100f4405824f89668129f9b7e8d205dc1980ff3c4cea390f36381e8 | 36 instructions, ROTQBY at 0xb8 | 40 instructions, 0xb0 opcode 0x35200180 |

A separate read-only observer calls the production loader and independently
checks the entire loaded 256 KiB local-store against actual PT_LOAD ranges,
then runs from natural entry. For the six genuine ALU ROTQBY operations (all
count 0) and one FPU ROTQBY (count 4), an independent byte-array oracle checks
all register/flag results and unchanged entire LS. The FPU result vector
is `0000029000000000ffffffffffffffff`. Incorrect oracle (flipped expected
bit) fails independently for both inputs. The wrapper authenticates full
ELF SHA-256 and confirms unchanged source bytes, exact ordinary CLI
unsupported-stop/return code 1, and independent observer evidence.

```sh
make all build/inspect_public_spu_legacy_046
python3 tools/verify_public_spu_legacy_046.py build/cellseed /path/spu_alu.spu.elf /path/spu_fpu.spu.elf
```

The historical 0.45 CWD observer now stops its bounded run at the same
ROTQBY boundary instead of requiring ROTQBY to remain unsupported; its
state and negative-oracle checks are unchanged.

Neither test has completed, printed expected guest output, or achieved SPU
system lifecycle. No game, frame, FPS, encrypted executable, or external
binary content is shipped.
