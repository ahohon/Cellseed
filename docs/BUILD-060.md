# Cellseed 0.60: build and release QA

Cellseed is a partial, independent PS3 emulator prototype, not a game-capable release. Python 3.9+ and a C++20 compiler are required for native builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler. The scripts do not install tools, download game data, or invoke external ELF files.

From the source root:

```sh
python3 -B tools/build_060.py --qa --run-qa -j 3
python3 -B tools/build_060.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_060.py
python3 -B tools/package_060.py --out ../delivery-060 --windows-build build-060
python3 -B tools/repository_hygiene.py ../delivery-060/Cellseed-0.60-source.zip --release 60
```

Omit `--windows-build` for source-only packaging; the output directory must be new. Verify archive SHA-256 values and extract the main Windows archive **and all its numbered QA overlay archives** into the same empty destination. If growing standalone diagnostic observers exceed the main archive size budget, they retain their original root-level paths inside the QA overlays; the main archive keeps the launcher, runtime, demo, owned menu captures, and documentation. No individual archive may exceed 20 MiB. Run `Cellseed-QA.exe` without arguments. The runner creates a new log folder, launches only packaged executable and fixture names, requires specified exit codes, and checks documented required/forbidden output markers.

This release retains 733 cases from the 0.59 QA and adds 37 new cases (770 total):

- Twenty owned final-detached and nine third-poster semaphore CLI modes; a separate direct final-detached scheduler/memory-state observer, with 49,313 checks.
- Four SPU instruction/printf cases: MPYHHAU, AHI, bounded signed decimal format, SFHI, with exhaustive independent input vectors, alias/state checks and atomic refusals.
- MCRF field/alias/value and reserved-encoding coverage; bounded append-only private RAMFS and virtual chmod.
- The full developer test suite separately checks executable format preflight and independent RSX reference controls. No external files are needed for portable native QA.

### QA registration correction

The initial integrated portable QA pass was 737/770: 33 new case registrations had incomplete output-marker vectors but enabled the exact-output comparison. All 770 exit codes matched. The independent 20 final-detached and nine third-poster fixture checks, 49,313 direct scheduler/memory-state checks and original public proofs passed. All 37 new cases then retained their specified required and forbidden markers and reproduced their complete normalized output byte-for-byte in an independent repeated CLI run. The harness expectations now enumerate complete stable lines; the exact-output comparator (including its prior CRLF-only normalization) remains unchanged. This corrects QA registration, not emulator behavior, and does not suppress failures. Both the initial failure and corrected full-run summaries are retained as private validation logs, not source payloads. The corrected full pass finished 770/770, exit code 0, with no failures. Integrated Linux Release and package tests (5/5) also passed. Windows and public CI results are tracked separately.

## Optional authentic diagnostics

See [BUILD-059.md](BUILD-059.md), [BUILD-058.md](BUILD-058.md), [BUILD-057.md](BUILD-057.md) and [BUILD-056.md](BUILD-056.md) for prior external pinned fixture hashes and exact proof commands. No external ELF, raw captures, expected images, reference logs, firmware, SDK, keys, or games are bundled. These optional observers do not establish game compatibility or gameplay FPS.

- `inspect_public_semaphore_detached_final.exe` and `inspect_public_semaphore_poster_overflow.exe`, each used with the corresponding `tools/verify_public_semaphore_*.py`, the CLI and the unchanged original semaphore test ELF/reference. See [final detached](LV2-SEMAPHORE-DETACHED-FINAL.md) and [overflow poster](LV2-SEMAPHORE-POSTER-OVERFLOW.md). Even exact full output is not guest process exit.
- `inspect_public_spu_{mpyhhau_075,ahi_076,bare_decimal_077,sfhi_078}.exe`: the matching Python proof scripts compare against pinned unchanged original ALU and independent modern/historical references. See [MPYHHAU](SPU-MPYHHAU-075.md), [AHI](SPU-AHI-076.md), [decimal](SPU-BARE-DECIMAL-077.md), and [SFHI](SPU-SFHI-078.md). Prior output caps and replay boundaries are retained.
- For the independently built official unchanged PSL1GHT sample, each optional observer requires pinned plaintext ELF SHA-256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`: `psl1ght_mmapper_map.exe`, `psl1ght_mapped_lwmutex.exe` (also accepts explicit `--advance-mcrf` after the ELF), `psl1ght_rsxtimestamp_ramfs.exe`, `psl1ght_rsxtimestamp_chmod.exe`, `psl1ght_mapped_lwmutex_lock.exe`, and `psl1ght_initial_tls_lwmutex.exe`. Run separately with the pinned ELF. The documented guest mapping/output/mutex behavior is private and bounded; no context/frame or graphics execution claim. See [mapping](PSL1GHT-MMAPPER-SEARCH-MAP-083.md), [mapped mutex](PSL1GHT-MAPPED-LWMUTEX-CREATE-084.md), [MCRF](PPU-MCRF-085.md), [RAMFS](PSL1GHT-RSXTIMESTAMP-APPEND-RAMFS-086.md), [chmod](PSL1GHT-RSXTIMESTAMP-VIRTUAL-CHMOD-087.md), [mapped lock](PSL1GHT-MAPPED-LWMUTEX-LOCK-088.md) and [TLS mutex](PSL1GHT-INITIAL-TLS-LWMUTEX-089.md).

Source-level RSX MUL/half-MUL/ADD natural-window diagnostics and ninth-MAD disagreement refusal are exercised by `make -C fp-mov-reference test` with owned input controls. Optional original pinned shader witnesses and independent Vulkan checks use separately documented Makefile targets. These source-level diagnostics are not fixed portable or live rendering tests. They do not prove physical PS3 rendering fidelity.

[Executable preflight](EXECUTABLE-PREFLIGHT.md) explicitly refuses an SCE/SELF-family signature. It neither parses nor executes the container and does not decrypt/extract anything.
