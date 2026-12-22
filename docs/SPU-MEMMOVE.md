# Independent SPU memmove: overlapping ranges in both directions

Base: the [finished external memcpy patch](SPU-MEMCPY.md), SHA-256
`dfb538c727e9f85c5d7092ce4bc4d1c58e38c56f806568ee7e80785b24bd932e`.
One SPU instruction added: ORC. No loader, memory, MFC, PPU or graphics
change. The patch ships no upstream code, generated assembly, external ELF,
third-party toolchain, game or firmware.

## Input and reproduction

[IBM/Sony/Toshiba Newlib SPU memmove.c](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/memmove.c)
and its matching
[vec_literal.h](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/vec_literal.h)
are the unmodified three-clause BSD files at revision
`80c6ead24280c15ec859c63ce73924bb948b8323`. This is the machine-specific
SPU function, not the generic libc implementation. Its compiled forward
and backward loops execute as guest code; neither binary delegates to memcpy.

- C source SHA-256: `6c166cd2850a08eaf16997527af9ed582eabb060cc923502063604f21a9b0b23`.
- Header SHA-256: `29f17e21f2d5176d2df4567b0626a15cb207d6bef23124a16045a2db8d3d47e1`.
- GNU SPU GCC 9.5.0 and GNU SPU as/ld 2.40 (same build as
  [memcpy](SPU-MEMCPY.md)); no runtime libraries. The [Cellseed-owned
  caller](../tests/spu_memmove_caller.S) provides patterned data and two
  pointers into the same row of memory.

```sh
spu-gcc -O2 -ffreestanding -fno-builtin -I. -S memmove.c -o memmove.s
spu-as -o memmove.o memmove.s
spu-as -o caller.o /path/to/Cellseed/tests/spu_memmove_caller.S
spu-ld -Ttext=0x100 -Tdata=0x3000 -e _start -o memmove.elf caller.o memmove.o
```

| Mode | Assembly SHA-256 | GNU ELF SHA-256 |
|---|---|---|
| -O2 | `3f5cf285a02abf9268af8322c0ff9e26ffc7bf8f00b35014d722671c284d0025` | `d40ecfc204bf51586987eefa5ddc7d846b2ef11512d1c418deb24df5dfc993ed` |
| -Os, hints/scheduling disabled as for memcpy | `e76916c3e3ea6997e7b30e24dd16f80a67e81d5043b44b430a35852ba0b0b803` | `8eca3b65497f778b32d7a8f83f62ca8a0c893f3ac0af6fc83934a4b7c10fc816` |

## What actually stopped

Default input: 173 bytes, source 0x3043, destination 0x3049. The source and
destination overlap by 167 bytes. Copying in naive forward byte order would
corrupt the later source data. The forward control exchanges the pointers
without changing, relinking or patching the ELF.

| Profile | Before: exchanged pointers (forward) | Before: default backward | After: default backward |
|---|---|---|---|
| -O2 | STOP 0x2123, 206 retired; entire LS matched | ORC at PC 0x3d8, opcode 0x59298728, 52 retired | STOP 0x2123 at 0x110, **229** retired |
| -Os | STOP 0x2123, 154 retired; entire LS matched | ORC at PC 0x26c, opcode 0x5928d7a4, 43 retired | STOP 0x2123 at 0x110, **162** retired |

In each default case the returned pointer was 0x3049. From the
[IBM/Sony/Toshiba SPU ISA v1.2, p. 103](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf):
ORC complements the **second** input (RB), then ORs it with RA across all
128 bits. The normal regression includes asymmetric patterns, every bit
position and source/destination aliases including a shared input register.

## What was measured

The host oracle snapshots all original source bytes into a distinct array
before it changes the expected destination. It does not imitate Newlib's
direction selection, alignment or masks. Every case compares the entire
256 KiB local-store final state, guards and source bytes outside the
destination, original return pointer, unchanged r1 and r80–r127. Both address
orders are tested for all 256 pairs of low address nibbles. Selected lengths
cover zero through 511 bytes, with one-byte and one-byte-overlap separations,
identical pointers, nonoverlapping controls and valid low/high LS edges.

| Category (per binary) | Cases |
|---|---:|
| Nonempty overlapping, destination below source | 2882 |
| Nonempty overlapping, destination above source | 2883 |
| Identical pointers, nonempty | 209 |
| Disjoint, nonempty | 938 |
| Zero bytes, including identical pointers | 530 |
| **Total** | **7442** |

Both profiles passed: **14,884** complete state comparisons, including
11,530 genuine unequal-pointer overlapping moves. -O2: 126–397 instructions;
-Os: 54–372, counting the caller. No next unsupported instruction surfaced in
these executions. This tests the emitted guest binaries and the specified
non-wrapping address intervals, not a C-language equivalence proof,
all possible lengths, access traces, hardware timing, or other compilers.
The original vector implementation can access whole quads around the logical
range. No input or destination interval crosses the end of local store.

The [project-owned standalone fixture](../tools/make_spu_overlap_fixture.py)
moves bytes [1,9) to [4,12) of a 16-byte row, using ORC to preserve both
outer regions. It reloads the actual stored result:
`00010203 01020304 05060708 0c0d0e0f`. Ten instructions, PC 0x124,
fixture SHA-256 `9b4afefd2506cf2675c858a04bce6534bea6d629a2ee78a4bb8b3e6cb28ef009`.

## Commands

```sh
make -j4 test
make test-spu-memmove SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_MEMMOVE_SOURCE=/trusted/source/memmove.c SPU_VEC_HEADER=/trusted/source/vec_literal.h
```

The optional runner verifies the original source/header and the output
assembly/ELF digests before each profile executes, using trusted local tools
and no network. The regular suite needs no external source or compiler.
Host validation: Linux tests and ASan/UBSan SPU + memcpy/memmove regressions.
Not a game boot, Windows-native result or FPS measurement.
