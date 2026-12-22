#include "cellseed/cpu.hpp"

#include <array>
#include <charconv>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using namespace cellseed;
using Clock = std::chrono::steady_clock;

struct Observation {
    std::uint64_t retired;
    std::chrono::nanoseconds elapsed;
    std::array<std::uint64_t, 4> signature; // exact checked values, not a hash
};

Observation compute(std::uint64_t n) {
    Ppu ppu;
    Memory mem(512);
    ppu.gpr[5] = n;
    constexpr std::array code{
        0x38600000u, // li r3,0
        0x38800001u, // li r4,1
        0x7ca903a6u, // mtctr r5
        0x7c632214u, // add r3,r3,r4
        0x38840001u, // addi r4,r4,1
        0x4200fff8u, // bdnz -8
        0x44000002u,
    };
    for (unsigned i = 0; i != code.size(); ++i) mem.write(4 * i, 4, code[i]);
    const auto start = Clock::now();
    const auto result = ppu.run(mem, 3 * n + 4);
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
    if (result.reason != Stop::syscall || result.retired != 3 * n + 4 ||
        ppu.gpr[3] != n * (n + 1) / 2 || ppu.gpr[4] != n + 1 || ppu.ctr != 0 || ppu.pc != 28) {
        throw std::runtime_error("compute state mismatch");
    }
    return {result.retired, elapsed, {ppu.gpr[3], ppu.gpr[4], ppu.ctr, ppu.pc}};
}

Observation memory(std::uint64_t n) {
    Ppu ppu;
    Memory mem(512);
    ppu.gpr[5] = n;
    ppu.gpr[1] = 0x100;
    constexpr std::array<std::uint64_t, 4> seed{0x0123456789abcdefull, 0xfffffff1ull, 0xfff2ull, 0xf3};
    mem.write(0x100, 8, seed[0]);
    mem.write(0x108, 4, seed[1]);
    mem.write(0x10c, 2, seed[2]);
    mem.write(0x10e, 1, seed[3]);
    mem.write(0x10f, 1, 0x5a); // untouched byte
    // Mixed-width data, with a read and a write at each width per guest iteration.
    constexpr std::array code{
        0x7ca903a6u, // mtctr r5
        0xe8610000u, 0x38630001u, 0xf8610000u, // ld, addi, std
        0x80810008u, 0x38840001u, 0x90810008u, // lwz, addi, stw
        0xa0c1000cu, 0x38c60001u, 0xb0c1000cu, // lhz, addi, sth
        0x88e1000eu, 0x38e70001u, 0x98e1000eu, // lbz, addi, stb
        0x4200ffd0u, // bdnz -48
        0x44000002u,
    };
    for (unsigned i = 0; i != code.size(); ++i) mem.write(4 * i, 4, code[i]);
    const auto start = Clock::now();
    const auto result = ppu.run(mem, 13 * n + 2);
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
    const std::array actual{mem.read(0x100, 8), mem.read(0x108, 4), mem.read(0x10c, 2), mem.read(0x10e, 1)};
    const std::array expected{seed[0] + n, (seed[1] + n) & 0xffff'ffffu,
                              (seed[2] + n) & 0xffffu, (seed[3] + n) & 0xffu};
    if (result.reason != Stop::syscall || result.retired != 13 * n + 2 || ppu.ctr != 0 ||
        ppu.pc != 60 || mem.read(0x10f, 1) != 0x5a || actual != expected) {
        throw std::runtime_error("memory state mismatch");
    }
    return {result.retired, elapsed, actual};
}
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: ppu_bench compute|memory ITERATIONS\n";
        return 2;
    }
    const auto mode = std::string_view(argv[1]);
    const auto input = std::string_view(argv[2]);
    std::uint64_t iterations = 0;
    const auto end = input.data() + input.size();
    const auto parsed = std::from_chars(input.data(), end, iterations);
    if ((mode != "compute" && mode != "memory") || parsed.ptr != end || parsed.ec != std::errc{} ||
        iterations == 0 || iterations > 1'000'000'000) {
        std::cerr << "expected compute or memory, and iterations in [1,1000000000]\n";
        return 2;
    }
    try {
        const auto result = mode == "compute" ? compute(iterations) : memory(iterations);
        std::cout << "{\"workload\":\"" << mode << "\",\"iterations\":" << iterations
                  << ",\"retired\":" << result.retired << ",\"elapsed_ns\":" << result.elapsed.count()
                  << ",\"state\":[";
        for (auto i = 0u; i != result.signature.size(); ++i) {
            if (i != 0) std::cout << ',';
            std::cout << result.signature[i];
        }
        std::cout << "]}\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

