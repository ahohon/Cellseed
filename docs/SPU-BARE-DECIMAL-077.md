# Narrow SPU owned printf bare decimal

The existing host-owned, bounded printf grammar adds only exact bare `%d`,
interpreting the preferred 32-bit argument word as signed two's-complement
and emitting ordinary decimal digits, without padding. Negative magnitude
uses unsigned subtraction, including minimum int32, and converts with ten
bounded reverse-digit slots. `%02d`, `%08x`, `%%`, ASCII/LF literals remain
unchanged. All other width, flags, lengths, conversions and over-15-argument
requests still fail; no host printf, arbitrary formatting, unbounded sink,
or guest-controlled policy. Argument/format snapshots, return count,
mailbox ownership/order and three explicit host actions are unchanged.

New owned unit witness checks 1,920 signed int32 slots (128 calls of 15
arguments), signed limits and deterministic random input, independent
signed-wide textual oracle, actual return length and mixed old/new grammar,
exact 8KiB fill with INT32_MIN and one-byte-over atomic repeated refusal,
invalid syntax/argument count, unowned and changed-record atomic rejection.
Original 4/4 owned printf lifecycle and cumulative 4MiB exact cap tests pass.

Unchanged pinned public ALU now completes 50,883 records / 3,233,328 exact
bytes against both modern and historical reference (+168 / +9,618 bytes).
84 actual AHI instructions independently pass full-state oracle. All 168
actual bare `%d` slots in AHI and AI formats are compared directly against
signed-wide decimal of the real guest saved argument word in the observer
without reference bytes (42 negative, 84 positive, 42 zero), plus the
independent whole-record byte verifier. 24 settled drains total 3,146,014
bytes, 87,314-byte committed tail. Natural next unsupported instruction
0x0d000102 at PC 0x2dc0 after 7,823,539 retired, before fixed 4MiB cap.
Aggregate SHA256 7b14e050471485cc1105599bf907523b7ea82c2518c2fc5141ac5f1208a35e21.

The 0.76 historical format boundary is replayed explicitly before capture,
not falsely reported as a current rejection. It retains first AHI witness,
7,805,043 retired and the exact prior 50,715 records / 3,223,710 bytes.
No external ELF/reference included, no guest exit, PS3 frame, commercial
game or gameplay FPS claim.

```sh
make test-spu-bare-decimal-077
make build/inspect_public_spu_bare_decimal_077
python3 -B tools/verify_public_spu_bare_decimal_077.py build/inspect_public_spu_bare_decimal_077 alu /path/to/ALU.elf /path/to/modern.expected /path/to/historical.expected
```

With SFHI 0.78 present, the historical witness replays at an explicit
50,883-call limit (PC 0x16d98, 7,823,481 retired), retaining exact complete
output and all previous bare decimal and AHI witnesses. The 0.77 natural
unsupported instruction stop above is historical.
