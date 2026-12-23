> Historical release instructions: use the matching source at [the archived revision](https://github.com/ahohon/Cellseed/blob/998ccc111bb354f6a1c232143274273cf24ac66e/docs/BUILD-059.md). Current release entrypoints are in BUILD-060.md.

# Cellseed 0.59: build and release QA

Cellseed is a partial, independent PS3 emulator prototype, not a game-capable release. Python 3.9+ and a C++20 compiler are required for native builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler. The scripts do not install tools, download game data, or invoke external ELF files.

From the source root:

```sh
python3 -B tools/build_059.py --qa --run-qa -j 3
python3 -B tools/build_059.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_059.py
python3 -B tools/package_059.py --out ../delivery-059 --windows-build build-059
```

Omit `--windows-build` for source-only packaging; the output directory must be new. Verify archive SHA-256 values and extract the main Windows archive **and all its numbered QA overlay archives** into the same empty destination. Run `Cellseed-QA.exe` without arguments. The runner creates a new log folder, launches only packaged executable and fixture names, requires specified exit codes, and checks outputs. It preserves all 687 prior outcomes and adds 46 exact cases for **733 total**:

- Twenty actual owned first-joinable-poster semaphore guest modes, twenty-one actual second-poster modes, with 36,122 and 42,907 independent memory/scheduling checks. Capacity, three actual detached waiter prerequisites and real poster join/reap lifetimes, aliasing, priority/order, deadlines, invalid arguments and atomic refusals are verified. No unbounded scheduler claim.
- An explicitly separate 4,194,304-byte cumulative SPU printf sink cap with a fixed 262,144-byte settled buffer; ownership and atomic refusal controls, prior 1/2MiB and 8/64/256KiB cases retained. The printf service remains linked only to the owned test and optional observers, not the ordinary CLI.
- Independent MPYHHA and MPYHHU four-lane vector cases (176,384 each), all accepted, exhaustive 16-bit selected source high halves with signed/unsigned edge pairs, ignored low halves, original RT wraparound for signed accumulate, all register identities and alias partitions, complete GPR/FPSCR/PC/LS state. The neighboring unsigned-accumulate unsupported encoding remains an atomic refusal.

No external files are needed for portable QA. New guest CLI cases match complete combined output, normalizing only CRLF. Prior exact path resolver tests are retained. The new semaphore poster CLI test harnesses use the exact-path-first, suffixless-to-`.exe` fallback only when that file exists; no PATH search.

## Optional authentic diagnostics

See [BUILD-058.md](BUILD-058.md), [BUILD-057.md](BUILD-057.md) and [BUILD-056.md](BUILD-056.md) for prior external pinned fixture hashes and exact proof commands, including two headless flips. No external ELF, raw captures, expected images, reference logs, firmware, SDK, keys, or games are bundled. These optional observers do not make a game-compatibility or FPS claim. The following new observers are built by `--qa` but never called by the fixed self-contained QA runner:

- `inspect_public_semaphore_poster_joinable.exe` and `inspect_public_semaphore_poster_second.exe`; run the matching `tools/verify_public_semaphore*.py` with the CLI, observer, pinned unchanged external semaphore ELF and exact reference bytes. See [LV2-SEMAPHORE-POSTER-JOINABLE.md](LV2-SEMAPHORE-POSTER-JOINABLE.md) and [LV2-SEMAPHORE-POSTER-SECOND.md](LV2-SEMAPHORE-POSTER-SECOND.md). No guest process exit asserted when the actual guest remains stopped.
- `inspect_public_spu_mpyhha_072.exe`, `inspect_public_spu_printf_drain_073.exe`, and `inspect_public_spu_mpyhhu_074.exe`; the corresponding `tools/verify_public_spu_*.py` uses independent pinned modern/historical references. See [SPU-MPYHHA-072.md](SPU-MPYHHA-072.md), [SPU-PRINTF-DRAIN-073.md](SPU-PRINTF-DRAIN-073.md), [SPU-MPYHHU-074.md](SPU-MPYHHU-074.md). Explicit caps/unsupported instructions are not completion or game support.
- Three observers for the independently built official unchanged PSL1GHT sample, with pinned finalized plaintext ELF SHA-256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`: `psl1ght_spinlock_unlock.exe`, `psl1ght_initial_tls.exe`, and `psl1ght_mmapper_object.exe`, each separately invoked with that exact external ELF as sole positional input after verifying the hash. Refer to [PSL1GHT-SPARSE-SPINLOCK-UNLOCK-080.md](PSL1GHT-SPARSE-SPINLOCK-UNLOCK-080.md), [PSL1GHT-SPARSE-INITIAL-TLS-081.md](PSL1GHT-SPARSE-INITIAL-TLS-081.md), and [PSL1GHT-MMAPPER-PHYSICAL-OBJECT-082.md](PSL1GHT-MMAPPER-PHYSICAL-OBJECT-082.md). All profiles are bounded explicit host opt-ins; no fake syscall success, no reserve/object-to-map conflation, no renderer or frame. The SDK and sample ELF are not distributed.

Source-level RSX MAD-FRC natural-window, natural Static4 prefix, explicitly experimental SIN prefix and MAD agreement-domain extension references are separate diagnostics; `make -C fp-mov-reference test` exercises owned source controls. Optional original pinned shader witnesses and independent Vulkan checks use separately documented Makefile targets. These source-level diagnostics are not fixed portable or live rendering tests. No physical PS3 rendering fidelity or FPS measured.
