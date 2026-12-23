# Executable format preflight

The PPU/LV2 CLI routes accept supported plaintext ELF64 big-endian PPC64 `ET_EXEC` programs, subject to the existing loader bounds and selected ABI profile. File extensions are not a substitute for format checks. For example:

```text
cellseed --lv2-cell-page-ramfs-summary owned-homebrew.elf 100000
```

The loader checks the first four bytes before reading any ELF fields. It distinguishes:

- inputs shorter than four bytes (truncated format signature; the CLI independently refuses empty files);
- the `SCE`/SELF-family signature (identified by magic only, never validated, opened as a container, decrypted, or executed);
- unrecognized signatures (not supported executable inputs);
- the ELF signature with fewer than 64 bytes (incomplete or unsupported ELF64 header).

A complete ELF-looking header still undergoes all existing class, byte order, machine, ABI, program header, segment and entry-point checks. An SCE-looking input is rejected with code 1 and no guest instructions; there is no success or compatibility claim, no game-specific behavior and no container extraction or key handling. No extension changes this refusal. The existing 64 MiB input cap remains in effect, and the launcher still only admits ordinary local plaintext ELF input.

The tests generate all executable and invalid-format specimens locally. They exercise the actual CLI and verify unchanged memory and output-map state after the loader rejects the synthetic format cases. No commercial game files are used.

## Explicit image-only CELL_LV2 preflight

```text
cellseed --elf-preflight-cell owned-homebrew.elf
cellseed --elf-preflight-cell-sparse owned-modern-homebrew.elf
```

These routes inspect a compact CELL_LV2 executable using the same existing bounded loader policies as the corresponding image profiles. The second explicitly selects the established sparse high-static-data profile; it does not silently fall back or broaden the first. The rationale for separate loadable, TLS and BSS extents comes from the [ELF generic ABI program header specification](https://gabi.xinuos.com/elf/08-pheader.html#thread-local-storage); the pinned [PSL1GHT linker script](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/crt/lv2.ld) lays out low TLS and sparse high data. This is diagnostic access to the already implemented image profile, not new execution support.

The input cap is still 64 MiB. A private 32 MiB flat image, with the existing opt-in maximum of eight non-executable sparse regions and at most 16 MiB backing in the sparse profile, is discarded on exit. No CPU, process, PRX binding, stack, startup-TLS preparation, device, import or guest instruction is executed. No instruction budget is accepted by these routes. Code 0 and `status=validated-image-only` mean image validation alone; rejected images return code 1 and the first actual loader error. Both include `guest_started=0 retired=0`. Malformed CLI arguments return code 2.

On the pinned original finalized public PSL1GHT `rsxtimestamp.elf` (SHA-256 `a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`, not distributed in this source), the compact diagnostic rejects the high image with `invalid PT_LOAD file or guest memory range`. The explicit sparse diagnostic validates the image with entry/TOC `0x103f4`, TLS VA `0x565b0`, file bytes `0`, template bytes `1920`, and `sparse_image=1`. Both retire zero guest instructions. This does not imply a compatible process, complete imports, a GCM context, frame or game startup. The regression test builds its own separate sparse ELF and tests malformed bounds, flags, alignment, TLS, process and entry records, opaque containers, missing/oversized input and argument errors; external binaries are not required for release tests.

## Explicit pinned 0.82 sparse startup diagnostic (versioned diagnostic)

```text
cellseed --lv2-cell-sparse-startup-082 rsxtimestamp.elf [budget]
```

This is **execution of an exact diagnostic fixture**, unlike either image-only preflight above. It is an explicit, versioned opt-in to the previously verified 0.82 public plaintext observer startup model, not an ordinary game route or a fallback from the compact loader. Default and maximum budget are 100,000 guest instructions; invalid CLI budgets return code 2. Byte identity is checked before invoking the ELF loader. The only admitted SHA-256 values are the existing pinned external PSL1GHT `rsxtimestamp.elf` (`a1915ef7de3b60178d40cc9b50acd2decf0a62649e5f43dbb300571098ce9fc4`) and one in-tree-generated owned TLS/exit regression (`ebc2d307b5780872201208b2cb220e2e2e6cfaf362cf9d962cad556738813d62`). The small dependency-free SHA-256 identity helper follows [FIPS 180-4](https://csrc.nist.gov/pubs/fips/180-4/upd1/final) and is tested with known-answer vectors, including padding boundaries and one million bytes. The hash is a content pin; it is not a signature check, decryption or rights assertion. A renamed file can be admitted if its bytes are unchanged; startup `argv[0]` is its basename, with no inherited host environment or directory. Modified data (even nonloaded padding), arbitrary plaintext files and opaque container signatures refuse with code 1, `guest_started=0 retired=0`.

The shared startup helper is also used by the original physical-object observer. It performs the same exact sparse loader policy, explicit 32 MiB user arena, pre-existing RSX clear-state, spinlock initialization/reservation/lock/unlock and one physical-object gates; validates imports, original compact entry descriptor, main stack and validated sparse TLS. There is no new memory region, timer fast-forward, later mapped-object/TLS mutex profile, RAMFS, worker, renderer, host service or HLE permission. The loop steps one actual guest instruction at a time and stops on the original reason, budget or a no-progress return; no unsupported operation is substituted. Code 0 requires an actual zero-status guest exit, not image validation, budget completion or arrival at an unsupported instruction.

The public ELF is not bundled. On the exact public fixture, with the original name and budget 100000, the Linux Release CLI reproduces the 0.82 observer: 324 bound imports, 11 import calls, 1,535 retired instructions; `stop=unhandled-syscall` PC `0x20e2c`, opcode `0x44000002`, syscall `337`; TLS ready, GCM context 0, accepted publications 0, process code 1. The versioned route deliberately does not select later independent startup profiles; this exact stop was verified on the isolated 0.82 observer baseline and reproduced on the merged 0.61 Release with the later observer profiles kept separate. The owned fixture executes a load through r13, checks its pre-entry TLS value and reaches a real zero-status guest exit in seven instructions. Its lower budgets return code 1 with exact retired counts; malformed/changed inputs never start. This is diagnostic startup of an open plaintext sample only. SELF execution, commercial games, GCM context, frame or FPS are not implied.

## SCE-family outer-header diagnostic

```text
cellseed --sce-header-preflight FILE
```

This explicit diagnostic inspects **only the fixed 32-byte outer SCE header**. It is not a loader, is not a plain-ELF fallback, cannot establish authenticity or protection state, and never starts a guest. Public primary implementation evidence is the [RPCS3 outer `SceHeader::Load` field reader](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Crypto/unself.cpp) and independent public PS3 homebrew format writer's observed outer version/type pair [version 2 and type 1](https://github.com/flesniak/ps3-tools/blob/master/python-ps3pkg/fself.py). These are implementation references, not an official full container specification. The diagnostic independently decodes three big-endian scalar fields from the prefix: version, type, and declared header extent. It recognizes the observed version/type pair; all other pairs remain unsupported. The claimed header extent is checked against the fixed prefix and actual input size, using comparisons rather than potentially overflowing addition. The result `outer-header-observed` means this narrow syntactic check alone, not that any remaining header or executable is valid. `unsupported-layout` and `invalid-header-bounds` record other numeric cases. Short or non-SCE input, missing/nonregular files, and read errors are rejected.

The command opens regular input read-only, obtains its length and requests at most the fixed prefix. It does not interpret protection-related flags or key metadata, does not report or follow offsets or decode any subsequent header, does not process payload sizes, never extracts/decompresses/decrypts executable content, never verifies or bypasses a signature, and never enables CPU, imports or memory mapping. Every inspected SCE candidate still returns process code 1 and `guest_started=0 retired=0`. Malformed CLI arguments return code 2. File sizes beyond the ordinary ELF launch cap can be diagnosed without reading the whole file or increasing any loader allowance; they still cannot execute. Existing ELF/plaintext launch and preflight paths retain their original SCE refusal.

The regression constructs inert owned synthetic header specimens with opaque filler, not executable or signed content. It verifies all partial prefix lengths, unknown version/type, under/oversized declared header extents, unexamined fields and tail variation, large sparse input, malformed arguments, normal launch and both existing image preflight refusals. No external binaries or commercial files are used. A declared version/type and in-file header extent tell us only that a file has this outer layout; lawful executable admission, authentication, process startup, GCM and game execution are separate unsupported work. No game-specific assumptions are made.
