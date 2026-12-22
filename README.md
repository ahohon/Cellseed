# Cellseed

**Experimental PlayStation 3 emulator prototype in C++20.** Cellseed is an independent project exploring the Cell Broadband Engine, PS3 guest software compatibility and RSX graphics emulation. It is not a fork of another emulator.

> **Development status: 0.29 — research prototype.** Commercial games are not supported. God of War III has not booted in Cellseed, and no gameplay FPS has been measured.

## What works today

- Partial PPU interpreter, including integer, floating-point and VMX instructions, and partial SPU instruction and local-store/DMA emulation.
- Loading supported unencrypted guest ELF programs, bounded guest memory allocation, selected LV2 and library imports, a guest RAM filesystem, and TTY capture.
- Experimental GCM/RSX context setup, mapped FIFO commands, display-buffer registration and callback tracking. Unsupported operations stop explicitly rather than reporting fake success.
- Independent CPU rasterization and Vulkan graphics reference tests for selected vertex and fragment instructions, textures, depth and clipping.
- A Windows launcher and native QA suite for supported diagnostics.

## Verified milestones (0.29)

| Test | Result |
| --- | --- |
| Native Windows QA | 77/77 cases passed |
| Linux QA | 77/77 cases passed |
| Original PS3 Hello World ELF | Exact 13-byte output; process termination remains unresolved |
| Original public CPU tests | Nine tests produced 1,675,762 matching bytes across guest writes and observed pending stdio buffers; syscall 988 remains unresolved |
| Original public graphics homebrew (`primitives.ppu.elf`) | Reached `cellSysutilCheckCallback` after 15,971 guest instructions and 39 imports, with two registered display buffers; no rendered frame or completed flip |
| Vulkan DP4 reference diagnostics | 48/48 expected pixels on RTX 4070; separate Linux software-Vulkan diagnostics matched 96/96 pixels |

The Windows hardware used for the native checks was an Intel Core i5-14600KF and NVIDIA GeForce RTX 4070. These are conformance and diagnostic results, **not gaming benchmarks**. See [the build notes](docs/BUILD-029.md) and [historical technical notes](README.ru.md) for additional details and limitations.

## Roadmap

1. Extend PPU/SPU compatibility and guest process/thread lifecycle support.
2. Implement and validate GCM/RSX command execution, shaders, synchronization, framebuffers and display flips.
3. Produce a complete frame from genuine PS3 homebrew.
4. Work toward starting God of War III and entering gameplay.
5. Measure and optimize real gameplay for a stable 30 FPS (33.33 ms per frame), then investigate 60 FPS (16.67 ms).

The frame-rate targets are goals, not current results or release promises.

## Build and test

On Linux with a C++20 compiler, Make and Python 3:

```sh
make -j3 all test
```

For the Windows cross-build and QA workflow with Zig:

```sh
python -B tools/build_029.py --cxx zig --menu --qa --run-qa -j 3
```

See [BUILD-029](docs/BUILD-029.md) for exact prerequisites and host-specific details. Native Windows builds include a launcher and QA executable. Running the packaged native QA executable does not require Python.

## Project scope

This repository contains emulator source, project-authored fixtures, build scripts and technical documentation. It does not distribute commercial games, firmware, decryption keys or externally sourced guest binaries. External homebrew and conformance programs are used as independent test references; their respective licenses apply.

A project-wide license has not yet been selected. Do not assume that public visibility grants a general reuse license.
