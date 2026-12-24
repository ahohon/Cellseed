# Canonically padded plaintext SPU ELF name note

IBM *SPU Application Binary Interface Specification*, version 1.9,
[section 4.1.2, page 27 (PDF page 35)](https://www.ps3linux.net/ps3-filez/cellsdk-docs/3.1/standards/SPU_ABI-Specification_1.9.pdf#page=35),
specifies an SPUNAME note with a descriptor length divisible by four and
a NUL-terminated lookup name. The existing GNU-compatible note layout
may instead declare the unrounded string size and align the whole note.

The narrow existing static plaintext SPU ELF32 profile now admits both
representations: the old unrounded size (terminator at the exact end of
the declared descriptor) and a canonically rounded size (nonempty string,
terminator and up to three in-descriptor alignment bytes, every one zero).
The existing 4096-byte descriptor limit, exact note owner and type,
section bounds/alignment, paired nonallocated PT_NOTE/SHT_NOTE, no
PT_LOAD overlap, and all entry/segment checks remain. Empty or absent
terminator, nonzero suffix, inconsistent lengths, noncanonical
extra padding and mismatched or overlapping records refuse before
local-store writes. The separately selected legacy fixed-32 printable
nonterminated note case is unchanged. Name bytes remain opaque metadata;
this loader never treats them as a path or opens another file. No SCE,
SELF, encrypted/protected format or runtime environment note is admitted.

An independently generated simple plaintext ELF contained a terminating
`probe` name with unrounded descsz6 or rounded descsz8. On exact prior
public baseline 243d5b0 the first form ran two SPU instructions to
STOP `0x2123` with r3=(7,7,7,7), while the rounded form refused the note.
With this change, both yield identical real guest execution and rc0.
A separate CLI regression runs the existing seven-instruction owned
fixture under both strict and explicit legacy modes, with unchanged
result; corrupt name padding still refuses without guest execution.

The unit suite adds 40 valid and 24 refused cases across both profiles,
checking all three nonzero in-descriptor padding sizes, every padding
byte position, descriptor length through 4096, and full 256KiB
local-store state with unchanged registers/PC. Existing 8/8 unit groups
and 6/6 CLI tests pass. Unit suite Release and ASan/UBSan (leak detection
disabled) pass. Exact original open SPU ALU replay on this isolated
243d5b0 baseline still matches all 55,293 historical/current records
(3,491,880 bytes), same natural opcode `0x45404102` stop PC0x77e4,
8,389,708 retired; no broader execution claim is made. Neither an owned
commercial payload nor a protected executable is used.
