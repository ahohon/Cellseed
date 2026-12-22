# Cellseed 0.47: build and release QA

Cellseed is a partial independent PS3 emulator prototype, not a game-capable release. Python 3.9+ and a C++20 compiler are required for native builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler. The scripts do not install tools, download game data, or invoke external ELF files.

From the source root:

```sh
python3 -B tools/build_047.py --qa --run-qa -j 3
python3 -B tools/build_047.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_047.py
python3 -B tools/package_047.py --out ../delivery-047 --windows-build build-047
```

Omit `--windows-build` for source-only packaging; the output directory must be new.

The Windows package contains the CLI, main menu, self-contained fixed QA runner, and optional original draw-prefix observer. Extract into a fresh directory, then run `Cellseed-QA.exe` without arguments. The runner creates a new log folder, launches only packaged executable and fixture names, requires the specified exit codes, and checks outputs. It preserves all 301 prior cases and adds 20 exact checks: 15 actual owned event flag scenarios, both old-profile refusals, a budget stop without virtual-clock progress, 5,175 direct production LV2 flag memory/scheduling checks, and SPU AH/BISL (65,856/1,088 full-state checks with 127 rejected control fields). The new checks match complete combined output, normalizing only CRLF. No external files are needed for portable QA.

The separately invoked `primitives_draw_prefix.exe <original-primitives.ppu.elf> [strip.rgba] [loop.rgba]` diagnostic is intentionally not called by QA. It explicitly links the private software POINTS/stippled horizontal LINES/wide LINE_STRIP/smooth LINE_LOOP adapter and checks actual draw prefixes from the unchanged public homebrew sample as well as transactional rollback and legacy behavior. Verify inputs separately before invoking:

| External input | SHA-256 |
| --- | --- |
| Original PS3 plaintext ELF | `ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b` |
| Independent Vulkan LINE_STRIP raw RGBA (3,686,400 bytes) | `bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401` |
| Independent Vulkan LINE_LOOP raw RGBA (3,686,400 bytes) | `f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1` |

With only the ELF, the two-prefix proof runs; adding strip RGBA verifies three; adding loop RGBA verifies four. Both raw references are independent diagnostic artifacts; they and the original ELF are **not bundled**. Neither this observer nor portable QA produces a complete guest frame, real host present, or gameplay FPS. The default CLI remains renderer-null.

Packages are deterministic and include SHA256SUMS.txt. The explicit Windows allowlist verifies PE32+ x64 architecture, enforces ELF64 BE for PPU fixtures and ELF32 BE only for the four explicitly owned SPU note fixtures, regenerates every bundled owned ELF and replay fixture, and rejects altered copies. The source archive includes only allowlisted source files, excludes build directories, logs, capture data, commercial game assets, foreign ELF files and SDKs.
