/* SPDX-License-Identifier: MIT
  Owned synthetic synchronized DEC consumer: no SPURS or commercial code. */
.text
.global _start
_start:
    rdch $10, $ch8
    stqa $10, 0x200
    il $3, 32
    wrch $ch1, $3
    rdch $4, $ch0
    rdch $5, $ch8
    stqa $4, 0x210
    stqa $5, 0x220
    il $3, 0
    wrch $ch1, $3
    il $3, 32
    wrch $ch2, $3
    rdch $6, $ch8
    stqa $6, 0x230
    stop 0x123
