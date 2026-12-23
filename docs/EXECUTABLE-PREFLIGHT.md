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
