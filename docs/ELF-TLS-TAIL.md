# Compact plaintext ELF: pure `.tbss` at a load boundary

The [ELF gABI thread-local storage definition](https://gabi.xinuos.com/elf/08-pheader.html#thread-local-storage)
distinguishes the size of the initialized file image from the total TLS
template size, including zero-initialized SHT_NOBITS data. The existing pinned
open PSL1GHT rsxtimestamp template has a pure zero-file TLS image exactly at
the end of a low readable, non-executable RW load; that shape was formerly
admitted only if an unrelated high sparse-image profile was selected.

The compact CELL_LV2 loader now also accepts this same narrow plaintext
layout without a high sparse image: zero TLS file bytes, exact VA and file
cursor at the end of one low readable non-executable RW file-backed LOAD
with equal file/memory extents, valid existing size/alignment constraints,
and no alias of the reserved independent per-thread instance. No ordinary
source bytes are initialized or granted additional HLE buffer permissions.
The already-established TLS import initializes the separate instance from
its actual template metadata. Unknown addresses, ambiguous and malformed
headers, executable/read-only tail backing, nonzero initialization bytes
outside the LOAD, or unadmitted process profiles still refuse before image
commit. No dynamic linking, relocations or protected executable support is
added.

`make test-elf-tls-tail` locally generates an independently authored ELF,
with LOAD entries in ascending VA order and page-aligned offsets, and an
explicit SHF_TLS SHT_NOBITS `.tbss` section. The former loader rejected
this exact valid fixture. The new one executes the actual PPU guest through
a single real TLS-init import and exits 0 after 64 retired instructions:
12 TLS instance bytes initially zero, surrounding guards and the ordinary
source span unchanged, no extra HLE backing permission. Fourteen strict or
malformed controls preserve the previous image data and HLE permissions;
73 checks total. The existing sparse TLS and original open sample replay
remain distinct from these authored tests. This is not a game boot or a
claim to read a protected executable format.
