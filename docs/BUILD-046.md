# Cellseed 0.46: build and release QA

Cellseed is a partial independent PS3 emulator prototype, not a game-capable release. Python 3.9+ and a C++20 compiler are required for native builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler. The scripts do not install tools, download game data, or invoke external ELF files.

From the source root:

```sh
python3 -B tools/build_046.py --qa --run-qa -j 3
python3 -B tools/build_046.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_046.py
python3 -B tools/package_046.py --out ../delivery-046 --windows-build build-046
```

Omit `--windows-build` for source-only packaging; the output directory must be new.

The Windows package contains the CLI, main menu, self-contained fixed QA runner, and optional original draw-prefix observer. Extract into a fresh directory, then run `Cellseed-QA.exe` without arguments. The runner creates a new log folder, launches only packaged executable and fixture names, requires the specified exit codes, and checks outputs. It preserves all 281 tests from 0.45 and adds 20 exact checks: the opt-in production LV2 thread pair (all eight test groups, including the 2,168 memory/schedule checks) and owned SPU ELF load/execute coverage (strict and historical opt-in metadata, malformed note refusal, raw ELF refusal, budget stop, 1,280 ROTQBY full-state cases and existing SPU regressions). The new checks match complete combined output, normalizing only CRLF. No external files are needed for portable QA.

The separately invoked `primitives_draw_prefix.exe <path-to-original-primitives.ppu.elf>` diagnostic is intentionally not called by QA. It explicitly links the private software POINTS/stippled horizontal LINES adapter and checks two actual draw prefixes from the unchanged public homebrew sample, as well as rollback and legacy behavior. Verify original ELF SHA256 `ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b` before using it. To verify three prefixes, add a second argument pointing to the independent Vulkan LINE_STRIP raw RGBA oracle (3,686,400 bytes; SHA256 `bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401`), verified separately before invoking. The original ELF and raw reference are **not bundled**. Neither this observer nor portable QA produces a complete guest frame, real host present, or gameplay FPS. The default CLI remains renderer-null.

Packages are deterministic and include SHA256SUMS.txt. The explicit Windows allowlist verifies PE32+ x64 architecture, enforces ELF64 BE for PPU fixtures and ELF32 BE only for the four explicitly owned SPU note fixtures, regenerates every bundled owned ELF and replay fixture, and rejects altered copies. The source archive includes only allowlisted source files, excludes build directories, logs, capture data, commercial game assets, foreign ELF files and SDKs.
