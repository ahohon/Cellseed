# Real standalone SPU setjmp → longjmp round trip

A follow-up to [the independent Newlib setjmp check](SPU-NEWLIB.md). This delta
was developed against the 0.12 source **plus** the preceding GNU-note and
HBR/BRSL/BI patch (`42e002766cfbfe3230240dced2b923dac2361bd840a548509da5603b5c0ae295`).
It changes SPU integer/byte decoding, not the loader, MFC, PPU, or LV2.
No external source, object, ELF, cross-toolchain or SDK is included.

## What was observed

The original caller in tests/spu_longjmp_caller.S invokes the unchanged
[IBM/Newlib file](https://raw.githubusercontent.com/mirror/newlib-cygwin/b243d287e4b72277fbee525e454bf7c3a434ca55/newlib/libc/machine/spu/setjmp.S)
with a real jump buffer. It clobbers **all 48** saved nonvolatile vector
registers ($80–$127), changes the live stack vector, and calls the genuine
longjmp. A normal return from longjmp would hit the failure signal; a correct
transfer revisits setjmp's original return point and branches to success.
The old “ORI stopped at retired=0” direct-entry diagnostic never supplied a
valid jump buffer. The paired caller demonstrated the same first opcode after
110 legitimately retired guest instructions.

One fixed GNU 2.40 ELF, with the original library source unchanged, was run
after each incremental decoder addition. Each row is the next actual stop.

| Already supported in addition to the base | Next instruction | PC | Raw word | Retired |
|---|---|---:|---:|---:|
| none | ORI (assembler LR alias) | 0x2c8 | 0x040000ff | 110 |
| ORI | SF | 0x2d4 | 0x08007ffe | 113 |
| + SF | ROTQBYI | 0x2d8 | 0x3f833f7e | 114 |
| + ROTQBYI | FSMBI | 0x2dc | 0x3287807f | 115 |
| + FSMBI | AND | 0x2e0 | 0x183fff7e | 116 |
| + AND | CEQI | 0x3a4 | 0x7c000205 | 165 |
| + CEQI | intentional STOP 0x2123 | 0x1e4 | 0x00002123 | **172** |

For the default test input the CLI reports `spu.r3=37,1,4294967283,2147483648`.
Only the preferred word is the C return value. The other words are targeted
checks of the observed vector instructions, not promises of the C ABI.
There was **no further unsupported opcode on this path**. The unchanged
nonlocal transfer is not a test of arbitrary SPU programs, game compatibility,
host performance, Windows, hardware timing, or malformed jump contexts.

## State oracle and limits

Six independent initializations cover preferred-word requests 37, 0, -13,
-1, INT_MIN and INT_MAX. Zero must resume with 1; each nonzero int retains its
bit pattern (there is no invalid scalar int argument to longjmp). Invalid
buffers or expired execution contexts have no portable result and are not
treated as guest validation cases. The exact linked guest instructions are
unchanged between runs; the host only sets original test-data inputs in
local store. Different stack depths include a zero address delta.

The oracle pauses immediately before longjmp (110 instructions), explicitly
checks that the 48 registers were clobbered, then resumes for another 62
instructions. It compares all four lanes of the restored nonvolatile registers,
the link vector, the full stack vector, and the return vector. It independently
checks the 800-byte saved frame (50 quads) and 32 guard bytes both before and
after restoration. As implemented by this Newlib version, the second word of
the restored stack vector adds the difference between the saved and current
preferred stack addresses; the remaining stack words retain the saved value.
The check does not require the volatile registers to be restored.

Independent arithmetic/ISA checks cover all 65,536 FSMBI masks, all 128 raw
rotate immediates (only low four count bits), all 1,024 signed ORI/CEQI immediate
encodings, input/output aliasing, per-word subtraction wraparound, and
rejection of the unimplemented register-count form of rotate. An original,
redistributable 10-instruction ELF fixture combines all six instructions:
`tools/make_spu_longjmp_ops_fixture.py`. It is not labeled as Newlib code.

## Reproduce

Same trusted SPU as/ld 2.40 and pinned BSD-licensed source as in SPU-NEWLIB.md.
The offline helper checks the source hash before starting the assembler.

```sh
make -j4 test
make test-spu-newlib SPU_AS=/trusted/spu-as SPU_LD=/trusted/spu-ld \
  SPU_NEWLIB_SOURCE=/trusted/source/newlib/libc/machine/spu/setjmp.S
python3 tools/make_spu_longjmp_ops_fixture.py build/my-mask.elf
./build/cellseed --spu-elf build/my-mask.elf
```

Source SHA-256: `ba27ec9821bd83105f96a1197ed795ee5f2c9877a0adb5aa9c81e5322e4d0ac0`.
The external ELF built with the helper (`longjmp-pair.elf`, no stripping or
rewriting): `e41f6f761a0ff6d9a6911d73ae7b1579575190501452c571e66173a45fa2c7d6`.
The original small mask-only fixture: `76c5ed40771008c6d3f522f0af12ad7593fadfaf84750f1cb77f1f101973b0db`;
expected `retired=10`, signal 0x2123, and `spu.r3=4278255360,0,4278190335,0`.
Architecture references: [IBM SPU ISA v1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
pp. 55, 64, 97, 106, 132, 161 (FSMBI, SF, AND, ORI, ROTQBYI, CEQI).
