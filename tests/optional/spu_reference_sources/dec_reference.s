/* SPDX-License-Identifier: MIT
   Owned standalone synthetic DEC reference fixture. */
.text
.global _start
_start:
    il $3, 2
    wrch $ch7, $3
    il $3, 32
    wrch $ch1, $3
    rdch $4, $ch8
    rdch $5, $ch0
    rdch $6, $ch8
    il $3, 0
    wrch $ch1, $3
    il $3, 32
    wrch $ch2, $3
    rdch $7, $ch8
    stqa $4, 0x100
    stqa $5, 0x110
    stqa $6, 0x120
    stqa $7, 0x130
    stop 0x123
