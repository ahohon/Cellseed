# PPU VMX floating-point rounding/conversion

Power ISA v2.03 Book I section 5.10.3, pp.186–188; 5.5/5.6 pp.135–138.
VRFIN/VRFIZ/VRFIP/VRFIM convert binary32 to integral binary32 by nearest
ties-even, toward zero, +infinity, -infinity respectively. Finite exact
integers remain unchanged, signed zero is preserved, NaNs quiet their
original payload. VSCR.NJ flushes signed denormal sources to signed zero.
VCTUXS/VCTSXS scale by 2^UIM, truncate toward zero, then saturate only if
the truncated integer is unrepresentable; NaN converts to zero without SAT.
The exact signed minimum endpoint is representable (section 5.5 borderline
case; Appendix B's large-operand fast path is overbroad for exactly -2^31).
VCFUX/VCFSX convert signed/unsigned 32-bit integers to binary32 with exact
nearest-even rounding after dividing by 2^UIM. Power-of-two scaling in this
range is exact and cannot cause subnormal or overflow. FPSCR and CR untouched.
No estimates implemented. Reserved VRA field on four VRFI forms rejected.
Independent host IEEE oracle in tests only: explicit nearest-even rounding,
double precision exact scaling and truncation, bit comparison including signed
zeros and NaN payload, SAT/NJ/full-state and memory, both step and run.
65,540 cases include all immediate scales, register aliases, random raw data,
boundary magnitudes and rejected reserved encodings.
Real VPU blocker: VRFIN 0x1000020a at PC 0x155bc.
