> Historical release instructions: use the matching source at [the archived revision](https://github.com/ahohon/Cellseed/blob/0dd6ccad00ac8f0fb294496f7ba1dba4a254ddbb/docs/BUILD-057.md). Current release entrypoints are in BUILD-059.md.

# Cellseed 0.57: build and release QA

Cellseed is a partial, independent PS3 emulator prototype, not a game-capable release. Python 3.9+ and a C++20 compiler are required for native builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler. The scripts do not install tools, download game data, or invoke external ELF files.

From the source root:

```sh
python3 -B tools/build_057.py --qa --run-qa -j 3
python3 -B tools/build_057.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_057.py
python3 -B tools/package_057.py --out ../delivery-057 --windows-build build-057
```

Omit `--windows-build` for source-only packaging; the output directory must be new. Extract the main Windows archive **and all its numbered QA overlay archives** into the same empty destination, verifying all published SHA-256 values first. Run `Cellseed-QA.exe` without arguments. The runner creates a new log folder, launches only packaged executable and fixture names, requires specified exit codes, and checks outputs. It preserves all 596 prior outcomes and adds 43 exact cases for **639 total**:

- Eleven actual owned semaphore guest cases, eleven sequential joinable-reuse cases, and fourteen first-detached guest cases; independent bounded memory/scheduling observers check 53,145, 8,156, and 14,641 conditions respectively. Unsupported priorities, capacities, stale IDs, corrupted waits/state, and invalid lifetimes remain explicitly refused.
- Explicit SPU drainable printf sink: exact 1,048,576/1,048,576 cumulative owned bytes, with settled ownership and capacity/atomic refusal checks; existing smaller sink caps remain untouched. This service is linked only to the owned test and optional observers, not the ordinary CLI.
- SFH 161,312 independent eight-halfword vectors, all accepted, exhaustive 16-bit source patterns, complete state and borrow isolation; strict SFX 68,416 four-lane vectors (47,146 accepted, 21,270 rejected); distinct opt-in SFX low-bit model 68,416 vectors accepted, including 61,272 reserved lane witnesses. Strict/default and ADDX-only refusals remain tested independently; this is not universal hardware behavior.

No external files are needed for portable QA. New guest CLI cases match complete combined output, normalizing only CRLF. The CLI test harnesses resolve a build-produced exact filename first, with a suffixless-to-`.exe` fallback only when that file exists, never searching PATH; the independent unit test exercises native names, MinGW-style suffixes, both files existing, and missing paths.

## Separately invoked original homebrew diagnostics

See [BUILD-056.md](BUILD-056.md) for prior external pinned fixture hashes and exact proof commands, including two headless flips. No external ELF, raw captures, expected images, reference logs, firmware, SDK, keys, or games are bundled. These optional observers do not make a game-compatibility or FPS claim. The following new observers are built by `--qa` but never called by the fixed self-contained QA runner:

- `inspect_public_semaphore.exe`, `inspect_public_semaphore_reuse.exe`, `inspect_public_semaphore_detached.exe`: run the corresponding `tools/verify_public_semaphore*.py` with the CLI, observer, pinned unchanged external semaphore ELF and exact reference bytes. See [LV2-SEMAPHORES.md](LV2-SEMAPHORES.md) and corresponding reuse/detached documents. Natural unsupported exits remain explicit; no fake guest process exit.
- `inspect_public_spu_printf_drain_065.exe`, `inspect_public_spu_sfh_066.exe`, `inspect_public_spu_sfx_067.exe`, `inspect_public_spu_sfx_068.exe`: run the corresponding `tools/verify_public_spu_*.py` with independently pinned current/historical original references; check `--help` or source for argument order. Distinct strict/experimental models and hard cumulative cap are preserved. No successful original guest process-exit assertion.
- `static1_live_fifo_validation.exe`: the Python observer `tests/optional/static1_live_fifo_validation.py <observer> <static1.elf>` verifies the original first live capture without accepting execution, and the same command with `--state-prefix` admits only the 23 validated state packets (50 writes to 42 registers), advances GET 0x1000→0x1124, and refuses the actual CLEAR_SURFACE. No clear/draw, render, physical write, or presentation: [STATIC1-METADATA-STATE-PREFIX-074.md](STATIC1-METADATA-STATE-PREFIX-074.md).

The new original capture reference under `rsx-static1-capture-reference/` and exact FRC/MIN reference scripts under `fp-mov-reference/` are separate source-level CPU/Vulkan diagnostics, not fixed portable or live rendering tests. `make -C fp-mov-reference test` exercises owned controls; optional external source witnesses and Vulkan probes use pinned inputs and explicitly documented Makefile targets. No external captures or assets in the distributed source tree. No physical PS3 rendering fidelity or FPS measured.
