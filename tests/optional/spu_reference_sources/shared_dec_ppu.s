/* SPDX-License-Identifier: MIT
  Owned synthetic PPU shared timebase observation loop. r16 is caller-owned output. */
.text
.global _start
_start:
.Lloop:
    mftb 14
    mftbu 15
    std 14,0(16)
    std 15,8(16)
    b .Lloop
