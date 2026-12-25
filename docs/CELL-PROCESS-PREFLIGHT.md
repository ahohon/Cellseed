# Explicit CELL_LV2 process-record image preflight

These two narrow diagnostics expose two **already implemented** plaintext
ELF image validation profiles. They do not start a guest, allocate a guest
stack, initialize TLS, bind imports, instantiate devices, run callbacks,
extract a container or admit arbitrary process records. The existing compact
and sparse diagnostic and ordinary launch routes retain their old profiles
unchanged. SCE/SELF-family input remains unsupported; no signature or
protection handling, decryption, extraction, key or body processing.

```
cellseed --elf-preflight-cell-legacy-param public-legacy.elf
cellseed --elf-preflight-cell-sparse-psl1ght-param public-psl1ght.elf
```

Both require a nonempty validated process record in the selected existing
bounded `load_elf` profile, rather than silently accepting a different empty
record/profile. The compact legacy record has the previously supported exact
40-byte PHDR extent, revision 0x00330000, SDK 0x00400001, priority 1001, 64 KiB
stack and 1 MiB malloc page. The sparse PSL1GHT record is the public
32-byte format, revision 0x9000, SDK 0x192001, priority 0..3071, stack size
64 KiB or 1 MiB and 1 MiB malloc page, with existing default PPC segment and
bounded high-data image policy. These are existing core validation policies,
not new generalized ABI admission. Validated metadata is reported, not
executed. Image-only success returns 0; `guest_started=0 retired=0` always.
Invalid records, missing records, other layouts, incompatible image ranges
and opaque input remain rejected. The ordinary 64 MiB plaintext cap and all
ELF segment/entry/TLS rules are unchanged. Path suffixes do not determine
format. No instruction budget is accepted by these diagnostics.

## Independent open input compatibility matrix

All external executable files are already pinned public open fixtures and are
not included in Cellseed source archives. Public PS3autotests provenance:
[revision b5cff063354cbfaa8027621f39561e4a2a1543dc](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc),
including event flag, semaphore, static1 and the SPU ALU/FPU tests. Public
PSL1GHT MIT sample provenance: [revision 280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca](https://github.com/ps3dev/PSL1GHT/tree/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca),
using the previously pinned public ordinary plaintext finalized ELF artifacts
of rsxtimestamp, rsxtest, sputhread, spuparallel, and spurs. See existing
project documents on those tests for build/source provenance. These are
not a commercial dump or signed package. No external input is fetched by
this verifier, and all exact SHA-256 values are pinned in source.

| Open PPC64 ELF | Selected image profile | Validated entry / TOC |
|---|---|---|
| sys_event_flag.ppu.elf | compact | 0x1022c / 0x280a8 |
| sys_semaphore.ppu.elf | compact | 0x1022c / 0x280a0 |
| static1.elf | compact legacy-param | 0x1022c / 0x380f8 |
| rsxtimestamp.elf | sparse | 0x103f4 / 0x103f4 |
| rsxtest.elf | sparse PSL1GHT-param (1 MiB requested stack) | 0x103f4 / 0x103f4 |
| sputhread.elf | sparse | 0x103f4 / 0x103f4 |
| spuparallel.elf | sparse | 0x103f4 / 0x103f4 |
| spurs.elf | sparse PSL1GHT-param (64 KiB requested stack) | 0x103f4 / 0x103f4 |

All 8 selected images validate with zero guest execution. Earlier CLI only
exposed five of these eight successful image classifications; static1, rsxtest
and spurs could only be loaded with their corresponding internal optional
process-record observer profiles. This is a diagnostic coverage correction,
not new program execution support. Even on the admitted image profiles,
ordinary launch still refuses these three inputs prior to guest execution.
The existing explicitly selected compact event/semaphore execution routes
naturally stop at raw syscalls 82/90 (2,713/2,717 guest instructions); the pinned
rsxtimestamp sparse startup route naturally stops at raw syscall337 (1,535
instructions, 11 import calls). None is a successful guest exit.

Additional SPU diagnostics verify ALU/FPU strict section rejection, the existing
explicit legacy-name profile natural boundaries (163/254 retired, unsupported
instruction), and the unchanged PSL1GHT standalone spuparallel SPU ELF strict
entry (149 retired, natural channel16 fault without external MFC). Their PPU
image preflight rejects ELF32. This is not a SPU execution core change.

Run `python -B tools/verify_public_plaintext_loader_profiles.py /path/to/cellseed /path/to/open-fixtures`
with the exact eleven externally supplied named ELF files; use the documented
static1 and standalone `spuparallel-spu.elf` names for the respective open
public artifacts. It checks all hashes before using data and confirms them
unchanged after each CLI invocation. It verifies all eight actual image
metadata records, three SPU natural boundaries, three existing PPU execution
boundaries and unchanged ordinary launch refusal for the process-record
examples. Regular default tests do not require external fixtures: the new
CLI test authors bounded synthetic ELF specimens and covers true selected
profiles, missing/malformed records, wrong profile, wrong flags/ranges,
opaque signatures, truncated headers and rejected instruction-budget
arguments. Existing LV2 CLI tests remain unchanged and passing.

For focused repetition after recovering only named pinned fixtures, pass one or
more explicit `--only FIXTURE` options to the same verifier. For example:

```
python -B tools/verify_public_plaintext_loader_profiles.py build/cellseed /path/to/open-fixtures --only static1.elf --only sys_event_flag.ppu.elf
```

The full default still requires all eleven fixtures and performs its complete
original checks. An explicit selection runs all existing checks belonging to
the selected names, verifies every selected identity before execution, and
fails on missing, mismatched, unknown, or duplicate names. It does not discover
or silently skip available files, and concludes only with a `PASS SELECTED
ONLY` count. This is a quicker regression workflow, not additional guest or
format support.
