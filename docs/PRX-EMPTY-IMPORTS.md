# Baseline plaintext executables with no PRX imports

A zero-length import table is a valid linker output. The pinned MIT
PSL1GHT [lv2.ld](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/crt/lv2.ld)
places the import start/end symbols around the stub sections, and
[lv2-sprx.S](https://github.com/ps3dev/PSL1GHT/blob/280ed5d20a98c9b212e9a0a9c8f006ff1d9f18ca/ppu/crt/lv2-sprx.S)
stores the symbols in the baseline v2 record. Linking an independently
written three-instruction raw-exit PPC64 program with those original
public inputs and GNU binutils 2.42 produced coincident export/import
symbols at 0x1020c. The unfinalized System V ELF was inspected only;
it was not used as a finalized executable.

The existing PRX binder now accepts equal import endpoints for a
strict import-free baseline: aligned, nonzero read-only file-backed
boundaries (including the exact one-past boundary), empty exports,
known ABI/record alignment, and zero reserved extension fields.
Interior pointers into the PRX parameter record are refused.
The actual guest PRX parameter bytes must still be readable, read-only,
and equal to their original file bytes. All nonempty table validation
is unchanged. No descriptor/trap or slot is synthesized and the
reserved import arena is untouched; the binder records zero imports.
Unknown or unsupported import layouts still fail explicitly.

`make test-prx-empty` builds independently authored sectionless
plaintext ELF fixtures for v2 direct entry, v2 compact entry and
already-supported v4 compact entry. Both accepted endpoints and malformed
boundaries are checked with the native binder and unchanged guest
memory. The existing CLI must execute real instructions to query the
guest PID, sleep 23 virtual microseconds and exit with status 0 after
12 retired instructions and zero import calls. A deliberately wrong
guest comparison must instead exit with status 9. There is no
TLS initialization in these import-free test programs.
The existing read-only section inventory has a deliberately separate
section-based profile and does not infer import bindings for stripped
or sectionless images.

This is generic plaintext ELF startup compatibility. It does not
admit protected executables, encrypted containers, new dynamic linking,
foreign process capabilities, or imply any game launch.
