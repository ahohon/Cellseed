/* SPDX-License-Identifier: MIT
   Original synthetic fixture; capture the four argument GPR quadwords. */
.text
.global _start
_start:
    stqa $3, 0x100
    stqa $4, 0x110
    stqa $5, 0x120
    stqa $6, 0x130
    stop 0x123
