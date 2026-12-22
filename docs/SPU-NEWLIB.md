# Independent SPU call/return: GNU assembler + original IBM/Newlib setjmp

This is a narrowly scoped standalone SPU CPU/loader result, not a PS3 startup,
complete C library, longjmp, hardware timing, or game compatibility result.
The base was Cellseed 0.12 source (SHA-256
`95c02058b3c1b15f743c8fd6906d191756a2b83b53da1986c44d3ca7e3fb4c77`).
MFC, PPU, LV2, and the existing byte permutation paths are unchanged.

**External code, not bundled:** [IBM/Newlib SPU setjmp.S, immutable source](https://raw.githubusercontent.com/mirror/newlib-cygwin/b243d287e4b72277fbee525e454bf7c3a434ca55/newlib/libc/machine/spu/setjmp.S).
The source carries IBM's three-clause BSD notice. SHA-256 of exact file:
`ba27ec9821bd83105f96a1197ed795ee5f2c9877a0adb5aa9c81e5322e4d0ac0`.
No external code, object, ELF, prebuilt library, SDK or firmware accompanies
this patch; the caller and verification code are written for this project.

**Independent assembler/linker:** GNU binutils 2.40 (Debian
[upstream tarball](https://deb.debian.org/debian/pool/main/b/binutils/binutils_2.40.orig.tar.xz),
SHA-256 `d78c2d2eb24a9be1e02f8854cb1bd435556d7f584fb6bfb6b07e6527d43fc41d`),
configured `--target=spu-elf`. GNU as directly assembles unchanged setjmp.S
and the small original caller in tests/spu_newlib_caller.S; GNU ld uses its
normal SPU emulation with `-Ttext=0x100 -e _start`. No rewriting/stripping of
note sections or guest code. The optional helper requires the exact source SHA-256
and trusted local assembler/linker paths; no third-party build script is run.

| Stage, same newlib-probe.elf | Observed |
|---|---|
| Stock 0.12 | Rejected before guest execution: unsupported section type or attributes, index 2 (GNU .note.spu_name). |
| Only name metadata change | First actual unsupported instruction in independent function: HBR, PC 0x1e0, word 0x3580000d, 45 retired. |
| With HBR, BI and BRSL | Two calls to the unchanged setjmp; final stop at 0x12c, signal 0x2123, 120 guest instructions, r3=(0x120,0,0,0). |

The first call deliberately sets up a return label using existing instructions
before entering the independent function, so the first ISA failure is not in
the new caller. The second uses an ordinary BRSL. A separate integer oracle
initializes all registers with distinguishable vector lanes; it verifies both
800-byte save areas (100 quads, 400 distinct *positions*) and four surrounding
sentinels. Both ordinary returns report zero to the caller. In the exact GNU
2.40 build with basename `newlib-probe.elf`, the complete ELF SHA-256 was
`6185c63c0b3f689c39ffa275ab9423185bc2a4cfa466b13cf6baf4d026eae556`.
A **separate diagnostic**, selecting `longjmp` as entry without supplying a
valid jump context, stops before retiring its ORI at 0x218 (0x040000ff).
This is not a longjmp test pass.

For the later **valid**, complete save/longjmp/restore execution, see [SPU-LONGJMP.md](SPU-LONGJMP.md). The old direct-entry diagnostic above describes the pre-extension build only and is no longer run.

## Supported subset

- BRSL uses a signed, word-scaled PC-relative displacement. Only the preferred
  word gets the wrapped next PC; the other three words are zeroed. BI uses the
  preferred register word, clears its bottom two bits and wraps to 256 KiB LS.
  Interrupt-control variants and nonzero reserved fields are not supported.
- HBR (register hint, P=0) retires without changing architectural state; signed
  hint offsets are not control-flow transfers. P=1 prefetch mode, timing,
  reserved fields and interrupt handling are not modeled.
- The loader recognizes exactly one bounded, type-1 SPUNAME record (ELF32
  big-endian owner bytes + NUL, NUL-terminated descriptor of 2–4096 bytes,
  standard zero padding). It requires matching SHT_NOTE/PT_NOTE file extents,
  no SH flags/address, PT flags R, zero PT virtual/physical address and memory
  size, 16-byte alignment, and **no overlap** with the file-backed PT_LOADs.
  It never interprets the descriptor as a filename, maps it, or executes it.
  Other note kinds, allocated notes, note-only PH/SH without its counterpart,
  dynamics and overlays are not supported. The GNU emitter's definition is
  `bfd/elf32-spu.c:spu_elf_create_sections` in the upstream tarball.

ISA reference: [IBM SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
pp. 176 (BRSL), 178 (BI), 192 (HBR).

## Offline reproduction

```sh
make -j4 test
make test-spu-newlib SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_NEWLIB_SOURCE=/trusted/source/newlib/libc/machine/spu/setjmp.S
```

The normal test suite has no cross-toolchain or network dependency. It checks
link/return edge cases, modifier refusals, name-note bounds/format/pairing and
preflight-before-write. The separate target exercises unchanged external code.
