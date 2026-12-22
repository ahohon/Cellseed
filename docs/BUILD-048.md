# Cellseed 0.48: build and release QA

Cellseed is a partial independent PS3 emulator prototype, not a game-capable release. Python 3.9+ and a C++20 compiler are required for native builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler. The scripts do not install tools, download game data, or invoke external ELF files.

From the source root:

```sh
python3 -B tools/build_048.py --qa --run-qa -j 3
python3 -B tools/build_048.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_048.py
python3 -B tools/package_048.py --out ../delivery-048 --windows-build build-048
```

Omit `--windows-build` for source-only packaging; the output directory must be new.

The Windows package contains the CLI, main menu, self-contained fixed QA runner, and optional original draw-prefix observer. Extract into a fresh directory, then run `Cellseed-QA.exe` without arguments. The runner creates a new log folder, launches only packaged executable and fixture names, requires the specified exit codes, and checks outputs. It preserves all 321 prior cases and adds 19 exact checks: 14 actual owned mutex scenarios, both old-profile refusals, old-event-path operation in the new sync profile, 7,553 direct production LV2 mutex memory/scheduling checks, and 23,576 DFM two-slice vectors (16,886 accepted, 6,690 atomically rejected). DFM stimulus/expected rows are generated from the independent Python integer oracle, not the emulator, and bundled as a fixed text fixture, so portable QA needs no Python installation. The existing unsupported SPU fixture marker now uses DFMA because bounded DFM is supported. New QA checks match complete combined output, normalizing only CRLF. No external files are needed for portable QA.

The separately invoked `primitives_draw_prefix.exe <original-primitives.ppu.elf> [strip.rgba] [loop.rgba] [triangles.rgba]` diagnostic is intentionally not called by QA. It explicitly links the private bounded software adapters for actual draw prefixes from the unchanged public homebrew sample as well as transactional rollback and legacy behavior. Verify inputs separately before invoking:

| External input | SHA-256 |
| --- | --- |
| Original PS3 plaintext ELF | `ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b` |
| Independent Vulkan LINE_STRIP raw RGBA (3,686,400 bytes) | `bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401` |
| Independent Vulkan LINE_LOOP raw RGBA (3,686,400 bytes) | `f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1` |
| Independent Vulkan TRIANGLES raw RGBA (3,686,400 bytes) | `0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4` |

With only the ELF, the two-prefix proof runs; adding strip RGBA verifies three; adding loop RGBA verifies four; adding TRIANGLES RGBA verifies five. All three raw references are independent diagnostic artifacts; they and the original ELF are **not bundled**. Public event-flag proof uses the separate optional `inspect_public_pair_sync.exe` and is not portable QA. The observer only reads the fixed filename `sys_event_flag.ppu.elf` from its working directory (not arbitrary host data); it checks the actual emulated stop/state and prints genuine guest TTY bytes as hex. The source verifier independently authenticates the ELF SHA256 `f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4` (93,304 bytes) and expected output SHA256 `5f9051f574a9ad8094f45864cd5eccfd37580b0afdd65172564402d3372d26a2` (2,790 bytes), then compares the actual 1,881-byte prefix. Neither external file is included. From the source root: `python3 -B tools/verify_public_pair_sync.py /path/to/cellseed.exe /path/to/sys_event_flag.ppu.elf /path/to/sys_event_flag.expected --observer /path/to/inspect_public_pair_sync.exe`. The wrapper runs in an isolated temporary directory and checks unchanged guest input and no extra host files. Neither this observer nor portable QA produces a complete guest frame, real host present, or gameplay FPS. The default CLI remains renderer-null.

Packages are deterministic and include SHA256SUMS.txt. The explicit Windows allowlist verifies PE32+ x64 architecture, enforces ELF64 BE for PPU fixtures and ELF32 BE only for the four explicitly owned SPU note fixtures, regenerates every bundled owned ELF, replay and DFM text fixture, and rejects altered copies. The source archive includes only allowlisted source files, excludes build directories, logs, capture data, commercial game assets, foreign ELF files and SDKs.
