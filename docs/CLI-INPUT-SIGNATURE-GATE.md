# Read-only CLI signature admission before full input

All file-taking execution and ELF image-preflight routes classify the first
four bytes of a regular input before allocating a file-sized vector or
requesting remaining bytes. The existing per-route length caps are checked
first (64 MiB PPU, 4 MiB SPU ELF, 256 KiB raw SPU); empty and over-cap input
retains the original size error. Nonregular and missing paths refuse before
opening the stream. Classification and any later admitted read use the same
read-only stream, with an unbuffered file-buffer request before open.

For ordinary PPU/LV2 and custom GCM user-FIFO ELF execution, unknown magic,
short signature, incomplete minimum ELF64 header, or exact `SCE\0` signature
retain the earlier rejection messages. Explicit CELL_LV2 image-only
preflight preserves its `guest_started=0 retired=0` report. The pinned
sparse diagnostic keeps the existing exact pin-mismatch message for
non-ELF signatures or incomplete ELF64 headers, without hashing their body.
For SPU ELF, the existing generic plaintext/missing-header refusal is
preserved, and an exact SCE signature is reported explicitly. Raw SPU is an
explicit arbitrary-word mode with no required ELF magic; nevertheless it
refuses an exact SCE signature before requesting body bytes.

A recognized ELF magic and minimum file length are only admission to the
previous bounded loader (and startup digest pin where selected), not an
assertion that any deeper header or segment is valid. Existing ELF
validation and execution policies remain authoritative, and the explicit
32-byte SCE outer-header preflight remains separate, metadata-only and
always nonexecuting. No container payload, keys, extraction, authentication,
decryption or protected execution is supported. Input names/extensions do
not change this policy. No commercial content is tested.

`make test-cli-input-signature-gate` builds inert local signature specimens,
including exact-cap sparse files and cap-plus-one cases, misleading names,
all existing ELF routes, missing/nonregular paths (including a POSIX FIFO
where supported), and unchanged plaintext SPU/raw execution. The Linux proof
also uses a 24 MiB address-space limit with two inert 64 MiB specimens:
the previous CLI fails its file-sized allocation, while the new CLI still
returns the expected SCE/unknown diagnostics without guest output. This is
an allocation-bound proof, not an OS-level read syscall trace. No claim is
made about physical disk or kernel read-ahead, or concurrent path mutation.
