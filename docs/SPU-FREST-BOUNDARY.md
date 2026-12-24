# Open SPU FPU reciprocal-estimate boundary

This optional observer executes the pinned public ps3autotests SPU FPU ELF using the existing explicit all-NaN FESD policy and bounded 256 KiB output sink with a 4 MiB cumulative cap. It does not change processor semantics, default admission, or guest execution policy.

Build and run with independently obtained, pinned fixtures (the source tree does not bundle them):

```sh
make build/inspect_public_spu_frest_boundary
python3 -B tools/verify_public_spu_frest_boundary.py build/inspect_public_spu_frest_boundary fpu /path/to/spu_fpu.spu.elf /path/to/current.expected /path/to/historical.expected
```

The existing verifier pins the exact ELF and both references; the distinct observer checks full register, floating-status, local-store, mailbox, and host-output state in the original event path, including an atomic repeated refusal. The concrete output agrees with both published references through the original 33,396th record. Eight records with missing reference values are explicitly not numerically verified. No missing value is reconstructed.

The actual next unsupported instruction is FREST, PC 0x1118, opcode 0x37000102, with all four input words zero. IBM's [SPU ISA v1.2, pp. 215–216](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=215) describes the packed base/step format, divide-by-zero indication, and accuracy following interpolation and Newton refinement. The specified final reciprocal saturation for zero is not a specification of the exact initial packed estimate. No coefficient table, hardware-calibrated result, or guessed semantics is introduced.

This is an actual execution boundary, not a completed guest or a game launch.
