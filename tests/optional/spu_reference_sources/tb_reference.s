/* SPDX-License-Identifier: MIT
  Owned synthetic PPE timebase reader. No wall-time assumption. */
.text
.global _start
_start:
    mftb 3
    mftbu 4
    mfspr 5,268
    mfspr 6,269
    /* Legacy architectural XO371 encodings, same primary ISA TBR fields. */
    .long 0x7cec42e6
    .long 0x7d0d42e6
    std 3,256(0)
    std 4,264(0)
    std 5,272(0)
    std 6,280(0)
    std 7,288(0)
    std 8,296(0)
    sc
