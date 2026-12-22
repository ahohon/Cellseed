#include "cellseed/cpu.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>

namespace {
using cellseed::Memory;
constexpr std::array widths{1u, 2u, 4u, 8u};
#define REQUIRE(expr) do { if (!(expr)) { std::cerr << __FILE__ << ':' << __LINE__ << ": " #expr << '\n'; std::abort(); } } while (false)

void compare_write_and_read_against_byte_model() {
    std::array<std::uint8_t, 257> reference{};
    Memory mem(reference.size());
    std::mt19937_64 random(0x15141a22374ull);
    for (unsigned i = 0; i != 16384; ++i) {
        const auto width = widths[i % widths.size()];
        const auto end = reference.size() - width;
        const auto addr = (i % 7 == 0) ? end : static_cast<std::size_t>(random() % (end + 1));
        auto value = random();
        mem.write(addr, width, value);
        for (auto k = 0u; k != width; ++k) {
            reference[addr + width - 1 - k] = static_cast<std::uint8_t>(value % 256);
            value /= 256;
        }
        // Check the whole touched region and adjacent bytes, then compare for all widths.
        const auto first = addr == 0 ? 0 : addr - 1;
        const auto after = std::min(addr + width + 1, reference.size());
        for (auto p = first; p < after; ++p) REQUIRE(mem.read(p, 1) == reference[p]);
        for (const auto w : widths) {
            const auto start = static_cast<std::size_t>(random() % (reference.size() - w + 1));
            std::uint64_t expected = 0;
            for (auto k = 0u; k != w; ++k) expected = expected * 256 + reference[start + k];
            REQUIRE(mem.read(start, w) == expected);
        }
    }
    for (std::size_t i = 0; i != reference.size(); ++i) REQUIRE(mem.read(i, 1) == reference[i]);
}

void bounds_and_invalid_width_are_distinct_and_never_partially_write() {
    constexpr std::uint64_t original = 0x0123'4567'89ab'cdefull;
    Memory mem(8);
    mem.write(0, 8, original);
    for (const auto w : widths) {
        const auto almost = 9u - w;
        for (auto address : {std::uint64_t{almost}, std::numeric_limits<std::uint64_t>::max()}) {
            try { mem.write(address, w, 0); REQUIRE(false); } catch (const std::out_of_range&) {}
            try { (void)mem.read(address, w); REQUIRE(false); } catch (const std::out_of_range&) {}
            REQUIRE(mem.read(0, 8) == original);
        }
    }
    for (const auto w : {0u, 3u, 5u, 6u, 7u, 9u, std::numeric_limits<unsigned>::max()}) {
        for (auto address : {std::uint64_t{0}, std::numeric_limits<std::uint64_t>::max()}) {
            try { mem.write(address, w, 0); REQUIRE(false); } catch (const std::invalid_argument&) {}
            try { (void)mem.read(address, w); REQUIRE(false); } catch (const std::invalid_argument&) {}
            REQUIRE(mem.read(0, 8) == original);
        }
    }
}
void allocation_marker_ranges_and_zeroing() {
    constexpr std::uint32_t base=0x30000000, page=0x10000, total=64*page;
    Memory mem(8);
    REQUIRE(!mem.allocate_pages(0,page));
    REQUIRE(!mem.allocate_pages(page-1,page));
    REQUIRE(!mem.allocate_pages(total+page,page));
    REQUIRE(!mem.allocate_pages(std::numeric_limits<std::uint64_t>::max(),page));
    REQUIRE(mem.user_memory_size().available==total);
    // Single-page heads at both first and final ownership-array entries.
    auto first=mem.allocate_pages(page,page);
    auto middle=mem.allocate_pages(62*page,page);
    auto last=mem.allocate_pages(page,page);
    REQUIRE(first==base && middle==base+page && last==base+63*page);
    REQUIRE(!mem.allocate_pages(page,page));
    REQUIRE(!mem.free_pages(middle+page));
    mem.write(last,4,0xface1234);mem.write(last+page-4,4,0xdeadbeef);
    REQUIRE(mem.free_pages(last));
    REQUIRE(mem.allocate_pages(page,page)==last);
    REQUIRE(mem.read(last,4)==0 && mem.read(last+page-4,4)==0);
    REQUIRE(mem.free_pages(first) && mem.free_pages(middle) && mem.free_pages(last));
    // Full 64-page span, with interior ownership markers on every page.
    REQUIRE(mem.allocate_pages(total,16*page)==base);
    for(std::uint32_t i=1;i<64;++i)REQUIRE(!mem.free_pages(base+i*page));
    REQUIRE(mem.read(base,4)==0 && mem.read(base+total-4,4)==0);
    REQUIRE(mem.free_pages(base));
    REQUIRE(mem.user_memory_size().available==total);
}
}
int main() {
    compare_write_and_read_against_byte_model();
    bounds_and_invalid_width_are_distinct_and_never_partially_write();
    allocation_marker_ranges_and_zeroing();
    std::cout << "3/3 memory differential cases passed\n";
}

