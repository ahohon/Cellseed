# Cellseed 0.50: build and release QA

Cellseed is a partial independent PS3 emulator prototype, not a game-capable release. Python 3.9+ and a C++20 compiler are required for native builds. Windows x64 cross-builds use an installed Zig 0.14.1 compiler. The scripts do not install tools, download game data, or invoke external ELF files.

From the source root:

```sh
python3 -B tools/build_050.py --qa --run-qa -j 3
python3 -B tools/build_050.py --cxx /path/to/zig --target windows-x64 --menu --qa -j 3
make -j3 all test
python3 -B tools/test_package_050.py
python3 -B tools/package_050.py --out ../delivery-050 --windows-build build-050
```

Omit `--windows-build` for source-only packaging; the output directory must be new.

The Windows package contains the CLI, main menu, self-contained fixed QA runner, and optional original draw-prefix observer. Extract into a fresh directory, then run `Cellseed-QA.exe` without arguments. The runner creates a new log folder, launches only packaged executable and fixture names, requires the specified exit codes, and checks outputs. It preserves all 361 prior cases and adds 20 exact checks: 14 actual owned sibling-context modes, legacy-profile refusal, bounded nested-chain operation in the sibling profile, a budget stop without fabricated joins, 7,717 direct memory/scheduler checks, independent SPU outbound mailbox checks (5/5 lifecycle groups, 16,384 FIFO oracle operations), and 20,072 DFM invalid-class vectors (8,192 accepted, 11,880 atomically rejected). Previous DFM and FRDS corpora retain their exact counts and outputs. All DFM/FRDS stimulus/expected rows are generated from independent Python integer oracles, not the emulator, and bundled as fixed text fixtures, so portable QA needs no Python installation. New QA checks match complete combined output, normalizing only CRLF. No external files are needed for portable QA.

The separately invoked `primitives_draw_prefix.exe <original-primitives.ppu.elf> [strip.rgba] [loop.rgba] [triangles.rgba] [triangle-strip.rgba] [triangle-fan.rgba]` diagnostic is intentionally not called by QA. It explicitly links the private bounded software adapters for actual draw prefixes from the unchanged public homebrew sample as well as transactional rollback and legacy behavior. Verify inputs separately before invoking:

| External input | SHA-256 |
| --- | --- |
| Original PS3 plaintext ELF | `ad43dc4becaafc1c1b4167217de54863cb07bac9e4155a6480b3de33f4e8a76b` |
| Independent Vulkan LINE_STRIP raw RGBA (3,686,400 bytes) | `bebf2ad59e4b4ff8e63cc075f0559c3f173b99047aa4621f50d98eb86368a401` |
| Independent Vulkan LINE_LOOP raw RGBA (3,686,400 bytes) | `f2df4d65129fd577173f01a9cda946708f23ced96be58e4ab72c32d11ee97bd1` |
| Independent Vulkan TRIANGLES raw RGBA (3,686,400 bytes) | `0befe1417ebceb686ea3b13d9b4f2e5cfba00888f0a1eb7988e790d025c1f3b4` |
| Independent Vulkan TRIANGLE_STRIP raw RGBA (3,686,400 bytes) | `336e55722247349945ba51a2344efdece6bab1524fa6ecc32d6789509847343b` |
| Independent Vulkan TRIANGLE_FAN raw RGBA (3,686,400 bytes) | `99b5f05fff1e3566bf5403c049e18227eea611bfada5ad9226ee6395284adf34` |

With only the ELF, the two-prefix proof runs; adding strip RGBA verifies three; adding loop RGBA verifies four; adding TRIANGLES RGBA verifies five; adding TRIANGLE_STRIP RGBA verifies six; adding TRIANGLE_FAN RGBA verifies seven. All five raw references are independent diagnostic artifacts; they and the original ELF are **not bundled**. Public event-flag proof uses the separate optional `inspect_public_pair_sync.exe` and is not portable QA. The observer only reads the fixed filename `sys_event_flag.ppu.elf` from its working directory (not arbitrary host data); it checks the actual emulated stop/state and prints genuine guest TTY bytes as hex. The source verifier independently authenticates the ELF SHA256 `f8b6ef1368834eb061a4960c11b8dfae6bf4a7d16ad126ef62b1cdcbaf374fd4` (93,304 bytes) and expected output SHA256 `5f9051f574a9ad8094f45864cd5eccfd37580b0afdd65172564402d3372d26a2` (2,790 bytes), then compares the actual bounded prefix under the current model. Neither external file is included. From the source root: `python3 -B tools/verify_public_pair_sync.py /path/to/cellseed.exe /path/to/sys_event_flag.ppu.elf /path/to/sys_event_flag.expected --observer /path/to/inspect_public_pair_sync.exe`. The wrapper runs in an isolated temporary directory and checks unchanged guest input and no extra host files. The bounded three-context profile uses its corresponding optional `inspect_public_nested_sync.exe` and source verifier `tools/verify_public_nested_sync.py` with the same pinned external inputs. It confirms two actual created workers, 176,327 retired instructions, and the same exact 1,881-byte TTY prefix; the next sibling create is refused and guest exit has not occurred. The new bounded sibling profile has its own optional `inspect_public_sibling_sync.exe` and source verifier `tools/verify_public_sibling_sync.py` with the same pinned external inputs. It confirms three actual created workers, 176,441 retired instructions, and the same exact 1,881-byte TTY prefix; no guest exit has occurred. Neither this observer nor portable QA produces a complete guest frame, real host present, or gameplay FPS. The default CLI remains renderer-null.

Packages are deterministic and include SHA256SUMS.txt. If the Windows package exceeds 20 MiB, the packager emits a main ZIP and a QA ZIP (or numbered QA ZIPs) with the same versioned root. Extract **all** listed Windows ZIPs into the same fresh parent directory; do not overwrite any existing paths. Main contains SHA256SUMS.txt, QA contains SHA256SUMS-QA.txt or SHA256SUMS-QA-NN.txt. The archive members and manifests are disjoint, and the packager verifies their complete union against the allowlist. The top-level release SHA256SUMS.txt records each ZIP hash. If only one Windows ZIP is listed, no overlay is needed. The explicit Windows allowlist verifies PE32+ x64 architecture, enforces ELF64 BE for PPU fixtures and ELF32 BE only for the four explicitly owned SPU note fixtures, regenerates every bundled owned ELF, replay and DFM/FRDS text fixture, and rejects altered copies. The source archive includes only allowlisted source files, excludes build directories, logs, capture data, commercial game assets, foreign ELF files and SDKs.
