# Independent SPU arithmetic: unsigned 32-bit integers to binary64 bits

Patch relative to [the genuine strcmp tree](SPU-STRCMP.md), SHA-256
`bbca507ac4222a0130b7b7f53e4aa728870c9fdcf68ef132a04c6320a2dda8b5`.
Two **integer** operations were missing: SHL and SHLQBII. No floating-point
instruction, rounding mode, exception, FPSCR, loader, PPU, or memory-model
change. No third-party source, assembly, guest object/binary or toolchain
is redistributed.

## Real arithmetic workload

The [original GCC SPU runtime implementation of __float_unssidf](https://raw.githubusercontent.com/gcc-mirror/gcc/7a15b5060a83ea8282323d92043c6152e6a3e22d/libgcc/config/spu/float_unssidf.c)
comes from GCC 9.5.0 commit `7a15b5060a83ea8282323d92043c6152e6a3e22d`;
source SHA-256 `554268ece4412ed9308d45f4d74297ee100a8203b50808d88f8074e6d35a77b1`.
License: GPL-3.0-or-later with the GCC Runtime Library Exception 3.1.
Unchanged C was compiled with the existing GNU SPU GCC 9.5.0 /
GNU as and ld 2.40 tools (provenance in [SPU-MEMSET.md](SPU-MEMSET.md)).
The function constructs the exact binary64 representation with integer
instructions. All uint32 values have at most 32 significant bits, versus
binary64's 53, so every value fits exactly; zero maps to positive zero and
every nonzero result is normal. Host floating point is used neither in
the emulator nor in the scalar test oracle.

A separate [one-line C function](../tests/spu_u32_cast.c) uses an ordinary
C unsigned-int-to-double cast. GCC inlines a distinct sequence of integer
instructions for it; it **does not call** the external runtime function.
We ran both, not just instructions copied from a listing.

| Guest | Assembly SHA-256 | GNU ELF SHA-256 |
|---|---|---|
| GCC runtime -O2 | `f996b15e553a95e962c14c95115e891acc6dbb46e6e08e7ede8653950978a390` | `0b59d8c2ebc4bc1d8d28ba85ddf7234f969fc5b80961b884b8a464e60bbd62b4` |
| GCC runtime -Os with hints/scheduling disabled | `19fc7c9a067474b14445839b745bd298741e271e0ad6766611583e7dcf525d5d` | `1c84f78aa39d6252f72ec018b038aa23604b1c0834730c7ef0f41b7781af7135` |
| Plain C cast -O2 | `e12ad93667c9f74def9e934594673eebc53b55a9591435bfc5f2ebf93fb2f643` | `29d67a1b2f158b863e34910d6ddd6ccb93a146bad1def38e32a28e4edbec1fea` |

### Executed stops on the original -O2 helper

| Last change present | Stopped on | PC | Instruction | Retired |
|---|---|---:|---:|---:|
| Unchanged strcmp tree | SHL | 0x120 | 0x0b610183 | 6 |
| SHL | SHLQBII | 0x138 | 0x3f610503 | 12 |
| SHLQBII | caller's requested STOP 0x2123 | 0x10c | 0x00002123 | **16** |

The -Os runtime initially stopped on SHL at 0x114 after 3; now it returns
in 15. The C cast initially stopped on SHL at 0x120/0x0b610185 after 6;
it now returns in 16. The [caller](../tests/spu_u32_widen_caller.S) supplies
0xffffffff and also 0x80000001 in the next word. All three guests returned
and stored the following two doublewords:

| Input word | Exact returned bits |
|---|---|
| 4294967295 | 0x41efffffffe00000 |
| 2147483649 | 0x41e0000000200000 |

Only the preferred doubleword is the scalar C ABI result. The second
doubleword is an additional exact property of these pinned GCC sequences,
not mandated for other callers/compilers.

The later [SPU DFA/FPSCR milestone](SPU-DFA.md) advances the uint64 helper. The limits below are historical for this u32-only milestone.

## Tests and limits

- **5505 calls per ELF, 16,515 total**. Zero, one, all 32 powers of two
  and neighbours, every leading-bit/exponent band, values around 2^24,
  signedness boundary, UINT32_MAX, deterministic random inputs, and
  identical preferred values with differing nonpreferred lanes. The
  integer-only host oracle constructs exponent and fraction mathematically.
  Every case compares both returned 64-bit patterns, both stored patterns
  and the entire 256 KiB local-store image (includes guards, input and
  code), r1, r80–r127 and caller stop/signal. These are sample cases, not
  execution of all 2^32 inputs.
- [Primary IBM/Sony/Toshiba SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf):
  pp. 120, 123, 195 and 197. SHL uses the low six bits of each corresponding
  count word, zeroing each lane for counts 32–63. SHLQBII left-shifts
  the complete 128-bit register by the low three bits of I7, forwarding
  bits across word boundaries. A zero count copies the quad. Tests cover
  all 128 immediate fields × every source bit, complemented and one-hot
  inputs, all 64 mixed word shift counts, and source/destination aliases.
- The [project-owned scale/pack ELF](../tools/make_spu_scale_pack_fixture.py)
  scales four lanes by distinct powers of two then left-shifts the packed
  result across two word boundaries. Six instructions, PC 0x114; output
  `2345678b 579bde28 00000000 00000000`. SHA-256
  `1aafe44963b142de2fe0678dde11764a6ff9d5acdb0d8639c6e7020617104c95`.
- **Real next boundary, not a feature claim.** The related
  [unsigned 64-bit input GCC helper](https://raw.githubusercontent.com/gcc-mirror/gcc/7a15b5060a83ea8282323d92043c6152e6a3e22d/libgcc/config/spu/float_unsdidf.c),
  source SHA-256 `3cba3e2ea5df3ca7ca969868bd5dc8e3ad1750e740ddf0332c54eb3e03a30f85`,
  was actually compiled with default -O2 and the same caller with its target
  symbol changed to __float_unsdidf. With input 0xffffffff80000001, this
  guest still stops on SHLQBYI (byte shift, not implemented here), 0x1bc,
  opcode 0x3fe2058d, after 45. ELF SHA-256
  `5d46854dc5f10ac3d3864ad6d632fae78fe3b621b2ea404525d350a8ffd0af8e`.
  DFA (a double floating-point add) occurs next in its disassembly but was
  **not reached** by this ELF. A separate unit test confirms that DFA and
  the different SHLQBI register instruction still stop without retiring.
  No general floating-point arithmetic, single-precision extended handling,
  uint64 conversion, NaNs, signed infinities, denormals or FP flags are
  inferred or simulated by substituting the host's IEEE behavior.

## Offline commands

```sh
make -j4 test
make test-spu-u32-widen SPU_CC=/trusted/ps3dev/spu/bin/spu-gcc \
  SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_U32_WIDEN_SOURCE=/trusted/source/libgcc/config/spu/float_unssidf.c
```

The optional runner hashes the external source, generated assembly and all
three linked ELFs before executing them in the emulator. No network is used;
the default suite uses only original project fixtures. Linux host, with
ASan/UBSan for SPU tests and the three widening binaries. No hardware timing,
physical Cell comparison, Windows-native result, game boot or FPS claim.
