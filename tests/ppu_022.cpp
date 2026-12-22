#include "cellseed/cpu.hpp"

#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {
using namespace cellseed;
using U = std::uint64_t;
constexpr U sign = U{1} << 63;
constexpr unsigned ca = 1u << 29, ov = 1u << 30, so = 1u << 31;
constexpr U inputs[] = {0, 1, 2, 3, 0x7fffffffu, 0x80000000u, UINT32_MAX,
                        0x0123456789abcdefull, 0xfedcba9876543210ull,
                        sign - 1, sign, sign + 1, -U{3}, -U{2}, -U{1}};
struct Registers { unsigned out, a, b; };
constexpr Registers registers[] = {{0, 8, 7}, {4, 4, 5}, {5, 4, 5}, {31, 31, 31}};
constexpr unsigned flags[] = {0, 0x60000055u, 0x80000031u, 0xe000007fu};
constexpr unsigned encode(unsigned xo, unsigned rt, unsigned ra, unsigned rb, bool rc) {
    return (31u << 26) | (rt << 21) | (ra << 16) | (rb << 11) | (xo << 1) | unsigned(rc);
}
// First stops of the external CPU tests on the 0.21 RAMFS profile.
static_assert(encode(27, 9, 0, 0, false) == 0x7d200036u);
static_assert(encode(489, 0, 8, 7, false) == 0x7c083bd2u);

Ppu init(Registers reg, U a, U b, unsigned xer) {
    Ppu p;
    p.lr = 123; p.ctr = 456; p.xer = xer; p.cr = 0x53abcdefu;
    p.gpr[reg.b] = b;
    p.gpr[reg.a] = a;
    return p;
}

void check(Memory& mem, const Ppu& initial, unsigned opcode, unsigned dst, U value, unsigned xer) {
    Ppu target = initial;
    target.gpr[dst] = value;
    target.xer = xer;
    if (opcode & 1u) {
        const unsigned cond = value & sign ? 8u : value ? 4u : 2u;
        target.cr = (target.cr & 0x0fffffffu) | ((cond | (xer >> 31)) << 28);
    }
    mem.write(0, 4, opcode);
    for (bool single : {true, false}) {
        auto p = initial;
        const auto r = single ? p.step(mem) : p.run(mem, 1);
        if (p.gpr != target.gpr || p.xer != target.xer || p.cr != target.cr ||
            p.lr != target.lr || p.ctr != target.ctr || p.pc != 4 ||
            r.retired != 1 || r.reason != (single ? Stop::running : Stop::budget) ||
            r.pc != (single ? 0u : 4u) || r.opcode != (single ? opcode : 0u)) {
            std::cerr << std::hex << "opcode=" << opcode << " input xer=" << initial.xer
                      << " result=" << p.gpr[dst] << " expected=" << value
                      << " xer=" << p.xer << " expected=" << xer << '\n';
            throw std::runtime_error("PPU state mismatch");
        }
    }
}

std::size_t shifts(Memory& mem) {
    std::size_t count = 0;
    for (unsigned xo : {27u, 539u, 792u, 794u, 824u, 826u})
    for (auto reg : registers) for (U input : inputs)
    for (unsigned n = 0; n < (xo == 824 ? 32u : xo == 826 ? 64u : 128u); ++n)
    for (unsigned xer : flags) for (bool rc : {false, true}) {
        const auto p = init(reg, input, 0xabcdef0123456700ull | n, xer);
        const bool immediate = xo == 824 || xo == 826;
        const bool word = xo == 792 || xo == 824;
        const bool arithmetic = xo == 792 || xo == 794 || immediate;
        const auto op = encode(xo, reg.a, reg.out, immediate ? n % 32 : reg.b, rc)
                        | (immediate ? 2 * (n / 32) : 0u);
        const U distance = immediate ? n : p.gpr[reg.b] % (word ? 64u : 128u);
        U value = input;
        if (word) {
            value &= UINT32_MAX;
            if (value & (1u << 31)) value |= 0xffffffff00000000ull;
        }
        // Independent, one-bit-at-a-time reference, including overlong shifts.
        const U high = arithmetic ? value & sign : 0;
        bool lost = false;
        for (U i = 0; i < distance; ++i) {
            if (value % 2) lost = true;
            value = xo == 27 ? value * 2 : (value / 2) + high;
        }
        const unsigned expected = arithmetic ? (xer & ~ca) | (high && lost ? ca : 0u) : xer;
        check(mem, p, op, reg.out, value, expected);
        ++count;
    }
    return count;
}

std::size_t division(Memory& mem) {
    std::size_t count = 0;
    for (auto reg : registers) for (U x : inputs) for (U y : inputs)
    for (unsigned xer : flags) for (bool oe : {false, true}) for (bool rc : {false, true}) {
        const auto p = init(reg, x, y, xer);
        const U a = p.gpr[reg.a], b = p.gpr[reg.b];
        const U ma = a & sign ? -a : a, mb = b & sign ? -b : b;
        const bool negative = ((a ^ b) & sign) != 0;
        const U magnitude = mb ? ma / mb : 0;
        const bool invalid = !mb || (!negative && magnitude >= sign);
        const U value = invalid ? 0 : negative ? -magnitude : magnitude;
        const unsigned expected = oe ? (xer & ~ov) | (invalid ? so | ov : 0u) : xer;
        check(mem, p, encode(oe ? 1001 : 489, reg.out, reg.a, reg.b, rc), reg.out, value, expected);
        ++count;
    }
    return count;
}
} // namespace

int main() {
    try {
        Memory mem(4);
        const auto s = shifts(mem), d = division(mem);
        std::cout << s << " PPU shift cases, " << d << " DIVD cases passed (step + run)\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
