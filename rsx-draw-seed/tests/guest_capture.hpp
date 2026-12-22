#pragma once
#include "cellseed/cpu.hpp"
#include "rsx_draw_seed/draw.hpp"

#include <array>
#include <utility>
#include <cstdlib>
#include <iostream>

namespace cellseed_guest_fixture {
constexpr std::uint32_t code_at = 0x40, fifo_source = 0x100, vertex_source = 0x180;
constexpr std::uint32_t fifo_destination = 0x300, vertex_destination = 0x380;
constexpr auto guard = 0xa5;
constexpr std::array fifo{
    0x00041740u, 0x00001042u,          // attr0 VTXFMT, stride 16, float4
    0x00041680u, 0u,                   // attr0 VTXBUF, offset 0 into local snapshot
    0x400c1714u, 0u, 0u, 0u,           // cache invalidate sequence
    0x00041808u, 5u,                   // BEGIN TRIANGLES
    0x00041814u, 0x02000000u,          // three array vertices from index 0
    0x00041808u, 0u                    // END
};
constexpr std::uint32_t minus_one = 0xbf800000u, plus_one = 0x3f800000u;
constexpr std::array positions{
    minus_one, plus_one, 0u, plus_one,
    plus_one,  plus_one, 0u, plus_one,
    minus_one, minus_one,0u, plus_one,
};
constexpr std::array program{
    0x7ca903a6u, // mtctr r5     host arguments r3=fifo src, r4=fifo dst, r5=7 qwords
    0xe8e30000u, // ld r7,0(r3)
    0xf8e40000u, // std r7,0(r4)
    0x38630008u, // addi r3,r3,8
    0x38840008u, // addi r4,r4,8
    0x4200fff0u, // bdnz -16
    0x38600180u, // li r3,0x180   position source
    0x38800380u, // li r4,0x380   position destination
    0x38a00006u, // li r5,6       number of position qwords
    0x7ca903a6u, // mtctr r5
    0xe8e30000u, // ld r7,0(r3)
    0xf8e40000u, // std r7,0(r4)
    0x38630008u, // addi r3,r3,8
    0x38840008u, // addi r4,r4,8
    0x4200fff0u, // bdnz -16
    0x44000002u  // sc: ordinary test harness stop, not GCM or system call servicing
};
static_assert(fifo.size() * 4 == 56 && positions.size() * 4 == 48);

inline void check(bool good, const char* expr) {
    if (!good) { std::cerr << "FAIL: " << expr << '\n'; std::exit(1); }
}
#define CHECK(expression) cellseed_guest_fixture::check((expression), #expression)

template<class Range>
void install(cellseed::Memory& mem, std::uint32_t addr, const Range& words) {
    for (auto v : words) {
        mem.write(addr, 4, v);
        addr += 4;
    }
}

inline void poison(cellseed::Memory& mem, std::uint32_t address, std::size_t count) {
    for (std::size_t p = address - 1; p <= address + count; ++p) mem.write(p, 1, guard);
}

inline std::vector<std::uint8_t> window(const cellseed::Memory& mem, std::uint32_t address, std::size_t count) {
    CHECK(mem.covers(address - 1, count + 2));
    CHECK(mem.read(address-1, 1) == guard && mem.read(address+count, 1) == guard);
    std::vector<std::uint8_t> bytes(count);
    for (std::size_t i = 0; i < count; ++i)
        bytes[i] = static_cast<std::uint8_t>(mem.read(address + i, 1));
    return bytes;
}

struct Capture {
    std::vector<std::uint8_t> commands, vertices;
};
inline Capture capture(bool move_edge) {
    cellseed::Memory mem(1024);
    auto owner_fixture = positions;
    if (move_edge) { owner_fixture[0] = 0xbf000000u; owner_fixture[8] = 0xbf000000u; }
    install(mem, code_at, program);
    install(mem, fifo_source, fifo);
    install(mem, vertex_source, owner_fixture);
    poison(mem, fifo_destination, fifo.size()*4);
    poison(mem, vertex_destination, owner_fixture.size()*4);
    cellseed::Ppu ppu;
    ppu.pc = code_at;
    ppu.gpr[3] = fifo_source;
    ppu.gpr[4] = fifo_destination;
    ppu.gpr[5] = fifo.size()/2;
    const auto r = ppu.run(mem, 80);
    CHECK(r.reason == cellseed::Stop::syscall && r.pc == code_at + 4*(program.size()-1));
    CHECK(r.retired == 71 && ppu.ctr == 0);
    for (std::size_t i = 0; i < fifo.size(); ++i)
        CHECK(mem.read(fifo_destination + i*4,4) == fifo[i]);
    for (std::size_t i = 0; i < owner_fixture.size(); ++i)
        CHECK(mem.read(vertex_destination + i*4,4) == owner_fixture[i]);
    const auto commands = window(mem,fifo_destination,fifo.size()*4);
    const auto vertices = window(mem,vertex_destination,owner_fixture.size()*4);
    return {commands, vertices};
}
constexpr auto scissor_fifo_destination=fifo_destination-12;
inline Capture capture_scissor(bool moved, std::uint32_t horizontal, std::uint32_t vertical) {
    // Independent PPU slice writes the three scissor words into the 12 bytes
    // directly before the draw snapshot. Software joins the two guest slices.
    auto [commands,vertices]=capture(moved);
    constexpr auto start=scissor_fifo_destination;
    cellseed::Memory m(1024);
    // stw r4,0(r3); stw r5,4(r3); stw r6,8(r3); sc (harness stop).
    install(m,code_at,std::array{0x90830000u,0x90a30004u,0x90c30008u,0x44000002u});
    poison(m,start,12);
    cellseed::Ppu ppu;
    ppu.pc=code_at; ppu.gpr[3]=start;
    ppu.gpr[4]=0x000808c0; ppu.gpr[5]=horizontal; ppu.gpr[6]=vertical;
    const auto run=ppu.run(m,5);
    CHECK(run.reason==cellseed::Stop::syscall && run.pc==code_at+12 && run.retired==4);
    auto packet=window(m,start,12);
    packet.insert(packet.end(),commands.begin(),commands.end());
    return {std::move(packet),std::move(vertices)};
}
} // namespace cellseed_guest_fixture
