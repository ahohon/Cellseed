# Independent Newlib SPU strlen: first NUL in vectorized strings

Delta against the [finished memmove tree](SPU-MEMMOVE.md), patch SHA-256
`d7ee76f4922aa38ec7dc2f35b150fe481412e8c146120bdb3d07b4c7f16a0b4f`.
This extends the functional SPU CPU with ROTMA, GBB and CLZ. It ships no
upstream source, generated assembly, external object/ELF, SDK, game or firmware.

## Reproduced binary, not a host replacement

[IBM/Sony/Toshiba Newlib SPU strlen.c, three-clause BSD](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/strlen.c)
at commit `80c6ead24280c15ec859c63ce73924bb948b8323`:
`e7c6b3249a989256cd206ce9de1eaaf030ddbb8fa6b902c71df241d04b1ff1ec`.
The original C was not changed. Its only included headers are provided by the
same GNU SPU GCC 9.5.0 toolchain as in [the memset experiment](SPU-MEMSET.md);
we use GNU SPU as/ld 2.40 and no guest runtime library. This routine compares
16 bytes at a time, ignores bytes preceding an unaligned string pointer and
locates the first terminator; it isn't a synthetic scalar substitute.

```sh
spu-gcc -O2 -ffreestanding -fno-builtin -S strlen.c -o strlen.s
spu-as -o strlen.o strlen.s
spu-as -o caller.o /path/to/Cellseed/tests/spu_strlen_caller.S
spu-ld -Ttext=0x100 -Tdata=0x3000 -e _start -o strlen.elf caller.o strlen.o
```

| Mode | Assembly SHA-256 | GNU ELF SHA-256 |
|---|---|---|
| -O2 | `b16e1ec4bd5a7fa4d26a414e86456293098c89cc84fd93196f8c0d6f51f63bc2` | `e012ccb2d81b3f8d87366de7d5a8e8a5a29f5bce048a6d9ffe7854246fb6cc82` |
| -Os, hints/scheduling disabled as for memset | `4f929d7fdb9637e4362f2e6a43005ae1bd935daa7fa2df507a21b3afc9a3d852` | `dc8a8d3cfce42a78ed44335d868e9cdde4b9f445db607d3627a513987c2d5f9d` |

## Original stops and results

The [independent caller](../tests/spu_strlen_caller.S) passes 0x3047. Initial
zeros in the same quad precede that pointer; the first valid NUL is at
0x3098. The 81 bytes in between are nonzero and include high-bit values.

| Last change present | Stopped on | PC | Opcode | Retired |
|---|---|---:|---:|---:|
| Unchanged memmove tree | ROTMA | 0x12c | 0x0b41c185 | 9 |
| + ROTMA | GBB | 0x134 | 0x3640048a | 11 |
| + GBB | CLZ | 0x13c | 0x54a0058c | 13 |
| + CLZ | caller STOP signal 0x2123 | 0x108 | 0x00002123 | **65** |

These are successive real runs of the unchanged -O2 ELF. The separately
compiled -Os ELF initially stopped at GBB, 0x120/0x36400183 after 6; now
it returns in 70. Both return **81** in the ABI's preferred r3 word; the
other r3 words are not the string result.

## Correctness checks

- Scalar oracle: search the original flat byte image for the first NUL,
  independent of the guest's comparisons/gather/bit-count sequence.
- Each ELF passes **4336/4336** terminated strings: 16 start alignments ×
  every length 0..255, 96 additional lengths/alignment cases through 4095,
  64 strings whose terminator is the last physical local-store byte, and
  80 starts near the low LS boundary. Payloads contain high-bit bytes;
  zeros before the start and multiple zeros after the first are included.
- Every run compares *all* 256 KiB of local store to its input, checks the
  returned length, r1, r80–r127 and the expected return STOP. **8672**
  complete state checks across both profiles. -O2: 19–2324 retired; -Os:
  20–2580 including the caller. Unterminated strings or cross-end strings
  are intentionally not treated as valid C strlen calls. Full-state
  comparison detects final differences, not read/write traces.
- From the [original SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
  pp. 83, 88, 147: GBB gathers the least significant bit of every byte into
  the low halfword of preferred RT, in architectural byte order, clearing
  the rest of RT. CLZ counts each word independently, returning 32 for zero.
  ROTMA arithmetic-shifts each word right by its own negated count modulo 64;
  count 32–63 replicates the sign bit. The interpreter rejects nonzero
  reserved fields of GBB/CLZ; that is an explicit strict decoder policy,
  not a claimed hardware exception.
- ISA regressions: all 65,536 possible byte-low-bit patterns with unrelated
  high bits and in-place GBB; every leading-bit position and zero, all 64
  ROTMA counts, negative/positive mixed word lanes, source/destination
  aliasing, independent scalar sign-bit projection and reserved forms.
- The [project-owned standalone prefix-scan fixture](../tools/make_spu_prefix_scan_fixture.py)
  searches a 16-byte row starting at byte 4. It correctly ignores two earlier
  NULs and returns offset 7, despite a second valid NUL after the first.
  Eleven instructions; PC 0x128, SHA-256
  `3a67fd21e7f2718638fc0cbdc68dd3ea0ac0a76af48ebea3b0fbd1f52ace69f9`.

## Commands

```sh
make -j4 test
make test-spu-strlen SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_STRLEN_SOURCE=/trusted/source/strlen.c
```

The optional runner uses trusted locally installed tools and checks pinned
source/assembly/ELF digests before each profile executes. The standard suite
uses project-owned fixtures only, without Newlib source or a cross-compiler.
Linux host; additional ASan/UBSan runs for SPU/strlen/memset. No further
unsupported instructions observed in these test cases; no Windows/real
console, timing, game boot or FPS claim.
