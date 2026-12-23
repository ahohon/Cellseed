> Historical release instructions: use the matching source at [the archived revision](https://github.com/ahohon/Cellseed/blob/0dd6ccad00ac8f0fb294496f7ba1dba4a254ddbb/docs/BUILD-058.md). Current release entrypoints are in BUILD-059.md.

# Cellseed 0.58: build and release QA

Cellseed is a partial, independent PS3 emulator prototype, not a game-capable release. Python 3.9+ and a C++20 compiler are required for native builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler. The scripts do not install tools, download game data, or invoke external ELF files.

From the source root:

```sh
python3 -B tools/build_058.py --qa --run-qa -j 3
python3 -B tools/build_058.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_058.py
python3 -B tools/package_058.py --out ../delivery-058 --windows-build build-058
```

Omit `--windows-build` for source-only packaging; the output directory must be new. Verify archive SHA-256 values and extract the main Windows archive **and all its numbered QA overlay archives** into the same empty destination. Run `Cellseed-QA.exe` without arguments. The runner creates a new log folder, launches only packaged executable and fixture names, requires specified exit codes, and checks outputs. It preserves all 639 prior outcomes and adds 48 exact cases for **687 total**:

- Nineteen actual owned two-detached semaphore guest modes, twenty-two three-detached modes, with 25,244 and 36,867 independent memory/scheduling checks. Capacity, lifetimes, transfers, queue ordering, timeouts, aliasing and atomic invalid requests are tested on actual generated guests. Not unbounded thread scheduling.
- An explicitly separate 2,097,152-byte cumulative SPU printf sink cap with a fixed 262,144-byte settled buffer; ownership and atomic refusal controls, prior 1MiB and 8/64/256KiB cases retained. The printf service remains linked only to the owned test and optional observers, not the ordinary CLI.
- Independent MPYS and MPYHH four-lane vector cases (176,384 each), all accepted, exhaustive 16-bit selected source halves with signed edge pairs, ignored other halves, all register identities and alias partitions, complete GPR/FPSCR/PC/LS state.
- Explicit bounded sparse static image memory 26 checks: default memory size unchanged, high read-only writes and cross-region accesses refused, real high read/write PPU memory operation tested. Bounded mmapper reservation metadata 8,315 checks including all 8,192 page-edge probes remaining inaccessible. Reserving an address range does not map memory.

No external files are needed for portable QA. New guest CLI cases match complete combined output, normalizing only CRLF. Prior exact path resolver tests are retained. The new semaphore pair/trio CLI test harnesses use the exact-path-first, suffixless-to-`.exe` fallback only when that file exists; no PATH search.

## Optional authentic diagnostics

See [BUILD-057.md](BUILD-057.md) and [BUILD-056.md](BUILD-056.md) for prior external pinned fixture hashes and exact proof commands, including two headless flips. No external ELF, raw captures, expected images, reference logs, firmware, SDK, keys, or games are bundled. These optional observers do not make a game-compatibility or FPS claim. The following new observers are built by `--qa` but never called by the fixed self-contained QA runner:

- `inspect_public_semaphore_detached_pair.exe` and `inspect_public_semaphore_detached_trio.exe`; run the matching `tools/verify_public_semaphore*.py` with the CLI, observer, pinned unchanged external semaphore ELF and exact reference bytes. See [LV2-SEMAPHORE-DETACHED-PAIR.md](LV2-SEMAPHORE-DETACHED-PAIR.md) and [LV2-SEMAPHORE-DETACHED-TRIO.md](LV2-SEMAPHORE-DETACHED-TRIO.md). No guest process exit asserted when the actual guest remains stopped.
- `inspect_public_spu_printf_drain_069.exe`, `inspect_public_spu_mpys_070.exe`, and `inspect_public_spu_mpyhh_071.exe`; the corresponding `tools/verify_public_spu_*.py` uses independent pinned modern/historical references. See [SPU-PRINTF-DRAIN-069.md](SPU-PRINTF-DRAIN-069.md), [SPU-MPYS-070.md](SPU-MPYS-070.md), [SPU-MPYHH-071.md](SPU-MPYHH-071.md). Explicit caps/unsupported instructions are not completion or game support.
- Four observers for the independently built official unchanged PSL1GHT sample, with pinned finalized plaintext ELF SHA-256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`: `psl1ght_sparse_public.exe`, `psl1ght_spinlock_init.exe`, `psl1ght_mmapper_reserve.exe`, and `psl1ght_spinlock_lock.exe`, each separately invoked with that exact external ELF as sole positional input after verifying the hash. Refer to [PSL1GHT-SPARSE-STATIC-IMAGE-076.md](PSL1GHT-SPARSE-STATIC-IMAGE-076.md), [PSL1GHT-SPARSE-SPINLOCK-INIT-077.md](PSL1GHT-SPARSE-SPINLOCK-INIT-077.md), [PSL1GHT-MMAPPER-RESERVATION-078.md](PSL1GHT-MMAPPER-RESERVATION-078.md), and [PSL1GHT-SPARSE-SPINLOCK-LOCK-079.md](PSL1GHT-SPARSE-SPINLOCK-LOCK-079.md). All profiles are bounded explicit host opt-ins; no fake syscall success, no reserve-to-map conflation, no renderer or frame. The SDK and sample ELF are not distributed.

Source-level RSX MAX/FLR/FRC-pair/MAD references extend previous FRC/MIN controls; `make -C fp-mov-reference test` exercises owned source controls. Optional original pinned shader witnesses and independent Vulkan checks use the separately documented Makefile targets. These source-level diagnostics are not fixed portable or live rendering tests. No physical PS3 rendering fidelity or FPS measured.
