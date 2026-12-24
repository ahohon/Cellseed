# External public sys_process launch boundary

The GPLv2 public RPCS3/ps3autotests revision
[b5cff063354cbfaa8027621f39561e4a2a1543dc](https://github.com/RPCS3/ps3autotests/tree/b5cff063354cbfaa8027621f39561e4a2a1543dc)
contains the independent benign process-query conformance test
[`tests/lv2/sys_process/sys_process.cpp`](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_process/sys_process.cpp)
(source Git blob `55655492267af80b41099a45790351555c5efbdd`) and
[`sys_process.ppu.elf`](https://github.com/RPCS3/ps3autotests/blob/b5cff063354cbfaa8027621f39561e4a2a1543dc/tests/lv2/sys_process/sys_process.ppu.elf)
(97,692 bytes, Git blob `a407d08485385c4458da9305bd94514bb5d25d47`,
SHA-256 `94525e8afad06ef75d55935c339d108e9b85e1a0816e687b849434d2ae164133`).
The external file is plaintext big-endian PPC64 Cell LV2 ELF. Neither the
external ELF nor source/reference is bundled here.

The existing strict `--elf-preflight-cell` mode validates this image only:
entry `0x1022c`, TOC `0x28080`, zero-file TLS `0x202e4`, 132 bytes,
no retired guest instructions. The existing explicit `--lv2-cell-page-ramfs-summary`
profile then really executes 7,869 instructions and 25 PRX calls
after main TLS initialization. It writes exactly 25 channel-0 TTY bytes
`sys_process_getpid:\n0x1\n\n` and stops before the next unsupported raw
syscall 18 at `0x1abc4` (`0x44000002`). No RAMFS file is opened.

The public source calls `sys_process_getppid` immediately after printing
its PID; the published hardware reference includes a nonzero parent and a
platform-specific PID. Cellseed's existing process object has virtual ID
1, not the captured hardware ID. The RPCS3 independent implementation of
`sys_process_getppid` was expressly marked TODO returning 0 (source blob
`7521c63883c2482de1b742795e92386da183d99e`), not evidence of physical
semantics. No parent process, process hierarchy, object counts or stack
query has been fabricated; raw 18 remains unsupported. A TTY prefix and
natural stop are not guest exit.

```
make build/cellseed
python3 tools/verify_public_sys_process_boundary.py build/cellseed /absolute/path/sys_process.ppu.elf
```

This explicit developer diagnostic checks the exact pinned external file,
runs both existing profiles with private immutable test input, compares
complete status lines/TTY/return codes, and rejects unexpected host files.
No protected container, physical PS3 identity, game startup or FPS claim.
