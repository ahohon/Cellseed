#include "cellseed/dma.hpp"

#include <array>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <utility>
#include <vector>

using namespace cellseed;
namespace {
#define REQUIRE(expr) do { if (!(expr)) { std::cerr << __FILE__ << ':' << __LINE__ << ": " #expr << '\n'; std::abort(); } } while (false)

void sizes_and_alignment_matrix() {
    Memory ram(128);
    Spu spu;
    // Independent case table: expected legal offsets within a quadword.
    constexpr std::array<std::pair<unsigned, unsigned>, 7> rules{
        std::pair{1u, 0xffffu}, {2u, 0x5555u}, {4u, 0x1111u}, {8u, 0x0101u},
        {16u, 1u}, {32u, 1u}, {48u, 1u},
    };
    for (const auto& [size, offsets] : rules) {
        for (auto direction : {DmaDirection::get, DmaDirection::put}) {
            for (auto ea = 0u; ea != 16u; ++ea) {
                for (auto lsa = 0u; lsa != 16u; ++lsa) {
                    const bool should_pass = ea == lsa && (offsets & (1u << lsa));
                    const auto r = mfc_transfer(ram, spu, {direction, ea, lsa + 0x100, size});
                    REQUIRE(r.status == (should_pass ? DmaStatus::ok : DmaStatus::bad_alignment));
                    REQUIRE(r.transferred == (should_pass ? size : 0));
                }
            }
        }
    }
    for (const auto size : {0u, 3u, 5u, 15u, 17u, 31u, 127u, 16'385u, 0xffff'ffffu}) {
        REQUIRE(mfc_transfer(ram, spu, {DmaDirection::get, 0, 0, size}).status == DmaStatus::bad_size);
    }
}
void byte_copy_both_directions() {
    Memory ram(128);
    Spu spu;
    const std::array<std::uint8_t, 4> input{0xde, 0, 0xad, 0x87};
    ram.copy(0x24, input);
    ram.write(0x43, 1, 0x76);
    ram.write(0x48, 1, 0x76);
    spu.local.write(0x103, 1, 0x12);
    spu.local.write(0x108, 1, 0x34);
    const auto get = mfc_transfer(ram, spu, {DmaDirection::get, 0x24, 0x104, 4});
    REQUIRE(get && get.transferred == 4);
    REQUIRE(spu.local.read(0x104, 4) == 0xde00ad87u);
    REQUIRE(spu.local.read(0x103, 1) == 0x12 && spu.local.read(0x108, 1) == 0x34);
    const auto put = mfc_transfer(ram, spu, {DmaDirection::put, 0x44, 0x104, 4});
    REQUIRE(put && put.transferred == 4);
    REQUIRE(ram.read(0x44, 4) == 0xde00ad87u && ram.read(0x24, 4) == 0xde00ad87u);
    REQUIRE(ram.read(0x43, 1) == 0x76 && ram.read(0x48, 1) == 0x76 && spu.local.read(0x104, 4) == 0xde00ad87u);
}
void full_transfer_at_boundary() {
    Memory ram(mfc_max_transfer * 2);
    Spu spu;
    std::vector<std::uint8_t> bytes(mfc_max_transfer);
    for (unsigned i = 0; i != bytes.size(); ++i) bytes[i] = static_cast<std::uint8_t>((i * 13u + (i >> 8)) & 255u);
    constexpr auto lsa = Spu::local_size - mfc_max_transfer;
    ram.copy(mfc_max_transfer, bytes);
    REQUIRE(mfc_transfer(ram, spu, {DmaDirection::get, mfc_max_transfer, lsa, mfc_max_transfer}).transferred == bytes.size());
    REQUIRE(mfc_transfer(ram, spu, {DmaDirection::put, 0, lsa, mfc_max_transfer}).transferred == bytes.size());
    for (unsigned i = 0; i != bytes.size(); ++i) {
        REQUIRE(ram.read(i, 1) == bytes[i] && spu.local.read(lsa + i, 1) == bytes[i]);
    }
}
void rejected_ranges_copy_not_one_byte() {
    Memory ram(64);
    Spu spu;
    const auto last_quad = Spu::local_size - 16;
    constexpr auto sent = 0x1234'5678'9988'7766ull;
    for (auto addr : {0u, 8u, 32u, 40u, 48u, 56u}) ram.write(addr, 8, sent);
    for (auto addr : {0u, 8u, last_quad, last_quad + 8}) spu.local.write(addr, 8, sent);
    spu.local.write(last_quad - 16, 8, 0xcafeu);
    ram.write(16, 8, 0xbeefu);

    for (auto direction : {DmaDirection::get, DmaDirection::put}) {
        REQUIRE(mfc_transfer(ram, spu, {direction, 48, 0, 32}).status == DmaStatus::ram_range);
        REQUIRE(mfc_transfer(ram, spu, {direction, 0, last_quad, 32}).status == DmaStatus::local_range);
        REQUIRE(mfc_transfer(ram, spu, {direction, 0, Spu::local_size, 16}).status == DmaStatus::local_range);
        REQUIRE(mfc_transfer(ram, spu, {direction, std::numeric_limits<std::uint64_t>::max() - 15, 0, 32}).status
                == DmaStatus::ram_range);
        REQUIRE(mfc_transfer(ram, spu, {direction, 0, 0xffff'fff0u, 16}).status == DmaStatus::local_range);
    }
    // Inputs above share some sentinels. An independent sequence with different source/destination
    // patterns ensures the first valid bytes of an invalid transfer remain untouched.
    ram.write(48, 8, 0xaa00);
    spu.local.write(0, 8, 0xbb00);
    REQUIRE(!mfc_transfer(ram, spu, {DmaDirection::get, 48, 0, 32}));
    REQUIRE(!mfc_transfer(ram, spu, {DmaDirection::put, 48, 0, 32}));
    REQUIRE(ram.read(48, 8) == 0xaa00 && spu.local.read(0, 8) == 0xbb00);

    ram.write(0, 8, 0x77);
    spu.local.write(last_quad, 8, 0x99);
    REQUIRE(!mfc_transfer(ram, spu, {DmaDirection::get, 0, last_quad, 32}));
    REQUIRE(!mfc_transfer(ram, spu, {DmaDirection::put, 0, last_quad, 32}));
    REQUIRE(ram.read(0, 8) == 0x77 && spu.local.read(last_quad, 8) == 0x99);
    REQUIRE(ram.read(56, 8) == sent && spu.local.read(last_quad + 8, 8) == sent);
}
void invalid_direction_alias_and_smaller_local_store() {
    Memory ram(32);
    Spu spu;
    ram.write(0, 8, 42);
    REQUIRE(mfc_transfer(ram, spu, {static_cast<DmaDirection>(3), 0, 0, 16}).status == DmaStatus::bad_direction);
    REQUIRE(mfc_transfer(spu.local, spu, {DmaDirection::put, 0, 0, 16}).status == DmaStatus::aliased_memory);
    spu.local = Memory(8);
    REQUIRE(mfc_transfer(ram, spu, {DmaDirection::put, 0, 0, 16}).status == DmaStatus::local_range);
    REQUIRE(ram.read(0, 8) == 42);
}
}

int main() {
    sizes_and_alignment_matrix();
    byte_copy_both_directions();
    full_transfer_at_boundary();
    rejected_ranges_copy_not_one_byte();
    invalid_direction_alias_and_smaller_local_store();
    std::cout << "5/5 DMA cases passed\n";
}

