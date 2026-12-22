# PPU VMX estimate instructions: exact architectural subset only

Power ISA v2.03 Book I section 5.10.5, pp.191–192, and 5.6.2, pp.137–138:
VREFP (266), VRSQRTEFP (330), VEXPTEFP (394), VLOGEFP (458).
Implement signed-zero/infinity results, NaN propagation with quieting,
negative nonzero reciprocal-square-root/log2 -> canonical quiet NaN, and
log2 of exact powers of two (-149 <= unbiased exponent <= +127).
VSCR.NJ flushes signed denormal inputs before classification. No FPSCR,
CR, VSCR, or memory mutation. Reserved VRA rejected. All four lanes must be
within the exact subset, otherwise stop model-limit transactionally
(including mixed or aliased vectors).

Normal reciprocal and reciprocal-square-root estimates have relative error
at most 1/4096 in the ISA-defined range, but no unique implementation result.
Log/exp bounds are likewise not unique, and regular finite inputs remain
unsupported except exact powers for log. Exact numerical reciprocal is NOT
equivalent to silicon: the unchanged independent VPU fixture's +1 reciprocal
is 0x3f7ff800 rather than 0x3f800000.

Hardware evidence: Izcarti's real-PS3 experiment, RPCS3 PR #19783
(merged 2026-10-10), https://github.com/RPCS3/rpcs3/pull/19783
reports complete 2^23 mantissa sweeps and 2^20 random samples in both
NJ modes, 32-segment base/slope rule for reciprocal/rsqrt and 16-segment
rule for log/exp, zero mismatches against the author's dumps.
No raw measurement dataset or applicable permissive coefficient license
verified. In the PR (Oct 15) an MIT permission was granted to a separate
project; its repository was unavailable at review. That is not treated as
permission for Cellseed. Independent BSD Xenia Edge hardware capture coverage
is described as insufficient for deriving all 32 segments:
https://github.com/has207/xenia-edge/issues/303.
No external source code or coefficient table copied. No estimate chosen to
match a fixture. A complete Cell model needs independently licensed hardware
measurements/rules and a separate verification pass.

Tests: independent host IEEE classification and frexp exponent oracle,
32,772 states (8,644 exact, 24,124 model-limit, four reserved), complete
state and memory via both step/run, including mixed lanes and aliases.
