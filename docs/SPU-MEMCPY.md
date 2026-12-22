# Independent SPU memcpy, sizes 0–511

This delta is relative to the [completed -O2 memset patch](SPU-MEMSET-O2.md)
(SHA-256 `ed82692bf1badef85099891f2d2ff324f395cafdb3baeb7c6a227ecea1dd52c4`).
It adds CLGT, CLGTI and OR to the functional SPU CPU. No PPU, loader, MFC,
memory model, graphics or performance change. No external source, header,
compiled guest, toolchain, game or firmware is included.

## Reproducible external workload

The two original IBM/Sony/Toshiba Newlib files, both under three-clause BSD,
are pinned to commit `80c6ead24280c15ec859c63ce73924bb948b8323`:

| External input | SHA-256 |
|---|---|
| [memcpy.c](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/memcpy.c) | `8d446ef6c0f02dff171391691bd4e856b4e479dcc553a532a2e48ec190f05be2` |
| [vec_literal.h](https://raw.githubusercontent.com/mirror/newlib-cygwin/80c6ead24280c15ec859c63ce73924bb948b8323/newlib/libc/machine/spu/vec_literal.h) | `29f17e21f2d5176d2df4567b0626a15cb207d6bef23124a16045a2db8d3d47e1` |

Both files were left unchanged. GNU SPU GCC 9.5.0 (build hash and provenance
in [SPU-MEMSET.md](SPU-MEMSET.md)), and genuine GNU SPU binutils 2.40
compile/link the C code plus the [project-owned caller](../tests/spu_memcpy_caller.S).
There is no SDK runtime, host libc substitution or assembly patch. The
read-only vector constants emitted by GCC are part of the actual linked ELF.

```sh
spu-gcc -O2 -ffreestanding -fno-builtin -I. -S memcpy.c -o memcpy.s
spu-as -o memcpy.o memcpy.s
spu-as -o caller.o /path/to/Cellseed/tests/spu_memcpy_caller.S
spu-ld -Ttext=0x100 -Tdata=0x3000 -e _start -o memcpy.elf caller.o memcpy.o
```

| GCC flags (also -ffreestanding -fno-builtin) | Assembly SHA-256 | GNU ELF SHA-256 |
|---|---|---|
| -O2 | `401d3209aa97a5cf6907f6d9cfb74f445ee024ab3cfd51780199457ffdadd0dd` | `57a2fa037dd3d20c6d1e1cc990b55a2dd3901da0555dc58fafd168271ea4c791` |
| -Os -mno-safe-hints -mno-branch-hints -fno-schedule-insns -fno-schedule-insns2 | `05e12427d1e53be12a02bb4c14d907ac183b8f3978c28c0a06dde947bec6b17b` | `d31d43d477b0af4d611424e837591827a1fc9d058f62ef6d795db5f503fe1d82` |

## First failures actually reached for the same -O2 ELF

Default inputs are `dst=0x5009, src=0x3043, n=173`; the caller includes
a patterned source table. No branch or instruction was skipped in the guest.

| Last change present | Stopped on | PC | Instruction | Retired |
|---|---|---:|---:|---:|
| Unchanged previous branch | CLGT | 0x148 | 0x5801c30a | 14 |
| CLGT | CLGTI | 0x1a8 | 0x5c03cb9c | 38 |
| CLGTI | OR | 0x1b8 | 0x08270ca0 | 42 |
| OR | caller's requested STOP 0x2123 | 0x110 | 0x00002123 | **173** |

The separate -Os ELF reached the same return and STOP in 151 instructions.
In both the returned pointer was the original 0x5009. The host checks real
copied bytes (CLI register output by itself would not demonstrate this).

## What was independently checked

Per compiler profile:

- 16 source alignments × 16 destination alignments × 20 selected lengths
  from zero through 511. Additional cases use adjacent nonoverlapping ranges
  (including both in one quad), a one-byte separation, and low/high valid
  addresses, including the final local-store byte. Both address orders tested.
  Including the default case: **5255 per binary / 10,510 total**.
- A scalar host reference copies exactly the requested bytes into its own
  predicted complete 256 KiB local-store image. Every word is compared after
  every guest return, including the source, both guards, caller arguments,
  code and distant memory. The pointer, stack pointer and r80–r127 are also
  checked. These are final-state checks; the vector routine may read/write
  complete neighboring quads to preserve unselected bytes. No claim is made
  about memory-access traces or transient writes. Only disjoint requested
  ranges are used: **this is memcpy, not memmove**.
- -O2: 5255/5255; 93–320 retired per call including the caller. -Os:
  5255/5255; 51–361. No further unsupported instruction was reached in this
  corpus; these counts do not measure throughput or hardware cycles.
- From the [original ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
  pp. 102, 172–173: CLGT compares each 32-bit lane as unsigned; CLGTI **first
  sign-extends I10** and compares the resulting bit pattern as unsigned.
  Each result lane is all ones or all zeros. OR acts bitwise across the
  full register. Separate tests use bytewise lexical comparison, all I10
  patterns, bit differences, aliases and an unsupported adjacent opcode.
- The [independent little CLI fixture](../tools/make_spu_copy_mask_fixture.py)
  combines two comparisons as a lane mask. SHA-256
  `1b785ec09877270d1b9f78800d54fc547996537b58b1bc93a6f977ecf49ae7b7`.
  It returns masks `0xffffffff,0xffffffff,0,0` in 7 instructions; it does not
  pretend to be the external compiled function.

## Run locally

```sh
make -j4 test
make test-spu-memcpy SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_MEMCPY_SOURCE=/trusted/source/memcpy.c SPU_VEC_HEADER=/trusted/source/vec_literal.h
```

The optional runner is offline. It verifies both original source files and
both generated assembly and ELF digests before each profile is executed.
The default suite needs no external compiler or library source. The host was
Linux; address/undefined sanitizer checks were also run for SPU and the actual
compiled memcpy. No Windows, physical console, title boot or FPS claim.
