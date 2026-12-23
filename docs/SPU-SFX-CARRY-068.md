# Experimental SFX reserved-carry input policy

Default SFX behavior remains the strict 0.67 profile. A distinct explicit
`SpuSfxCarryProfile::low_bit_only_experimental` request permits carry inputs
with nonzero reserved upper bits and selects the low-bit formula. The old
ADDX experimental policy, six FESD policies, and default CLI are unchanged.
The SFX-only profile cannot enable reserved ADDX operands; the composed
constructor explicitly selects both carry policies.

IBM *SPU Instruction Set Architecture*, v1.2 (27 January 2007), p.69 defines
four independent words, subtracting RA from RB and an extra one when old RT's
least significant bit is zero. It also says the other 31 input bits are
reserved and should be zero. Therefore the LSB-only equation on reserved
inputs is an **experimental reference compatibility model**, not a general
architectural guarantee or a hardware test. Valid 0/1 carry inputs are
unchanged. All destination words are staged from pre-instruction state,
including aliases; FPSCR and local store are unaffected.

Primary source: https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf

The independently pinned modern ps3autotests original and historical 2014
PS3-derived reference agree for the first SFX rows with both even and odd
reserved carry inputs. Historical origin is documented by upstream commit
https://github.com/RPCS3/ps3autotests/commit/a3c7bf2fe6b637552fdbed1a6a1262bbc5871377 .
No reference data enters the emulator or observer. Only the external Python
verifier opens expected output after actual execution; fixture and reference
hashes are checked before and after. Neither original binary nor reference
is bundled. The observer retains independent full state checks and an explicit
host-owned drain, fixed 256 KiB current sink and hard 1 MiB cumulative cap;
no fake output or guest exit.

Independent test checks 68,416 full-state SFX vectors under SFX-only and
combined ADDX/SFX opt-ins (all accepted; 61,272 reserved lane witnesses).
Existing strict SFX tests remain 68,416 vectors across default and ADDX-only,
including 21,270 atomic refusals. The new original ALU run commits 16,521
rows / 1,048,524 bytes, exact to both pinned references, then naturally
stops on the 1 MiB cumulative cap (#2,535,186, PC 0x16d84). 5,497 actual
SFX instructions include 4,973 with a reserved carry word; all compare to
an independent signed-wide modular oracle with full register/LS/flags and
channel/host checks. The strict 0.67 profile still naturally refuses its
third SFX, preserving exact 11,027 rows / 696,908 bytes. No guest exit.
