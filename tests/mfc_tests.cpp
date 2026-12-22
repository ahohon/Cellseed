#include "cellseed/mfc.hpp"

#include <cstdlib>
#include <initializer_list>
#include <iostream>

using namespace cellseed;
namespace {
#define REQUIRE(expr) do { if (!(expr)) { std::cerr << __FILE__ << ':' << __LINE__ << ": " #expr << '\n'; std::abort(); } } while (false)
constexpr std::uint32_t wr(unsigned ca, unsigned rt) { return 0x21a0'0000u | (ca << 7) | rt; }
constexpr std::uint32_t rd(unsigned ca, unsigned rt) { return 0x01a0'0000u | (ca << 7) | rt; }
void program(Spu& s, std::initializer_list<std::uint32_t> words) {
    unsigned addr = 0;
    for (auto op : words) {
        s.local.write(addr, 4, op);
        addr += 4;
    }
}
void parameters(Spu& s) {
    s.gpr[1] = {0x80, 0x11, 0x22, 0x33}; // local-store address; only lane 0
    s.gpr[2] = {0x20, 0x44, 0x55, 0x66};
    s.gpr[3] = {16, 0, 0, 0};
    s.gpr[4] = {2, 0, 0, 0};
    s.gpr[5] = {0x40, 0x77, 0x88, 0x99};
}
void get_waits_for_command_and_clears_latches() {
    Memory ram(128);
    Spu s;
    MfcChannels channels(ram, s);
    parameters(s);
    ram.write(0x20, 8, 0x0123'4567'9abc'def0ull);
    s.local.write(0x80, 8, 42);
    // Spell the instruction words independently of the MFC header and demo.
    program(s, {0x21a00801u, 0x21a00902u, 0x21a00983u, 0x21a00a04u, 0x21a00a85u, 0x21a00a85u});
    auto r = channels.run(4);
    REQUIRE(r.reason == Stop::budget && r.pc == 16 && s.local.read(0x80, 8) == 42);
    REQUIRE(channels.counters().gets == 0);
    r = channels.run(1);
    REQUIRE(r.reason == Stop::budget && r.pc == 20 && channels.counters().gets == 1);
    REQUIRE(s.local.read(0x80, 8) == ram.read(0x20, 8));
    r = channels.run(5);
    REQUIRE(r.reason == Stop::channel_fault && r.retired == 0 && s.pc == 20 && r.detail == 21);
    REQUIRE(channels.fault() && channels.fault()->kind == MfcFault::missing_parameter && channels.counters().gets == 1);
}
void tag_update_masks_at_request_and_read_consumes_status() {
    Memory ram(128);
    Spu s;
    MfcChannels channels(ram, s);
    s.gpr[1] = {0x8000'0004u, 123, 123, 123};
    s.gpr[2] = {2, 0, 0, 0};
    s.gpr[3] = {0, 0xdead, 0xdead, 0xdead};
    s.gpr[31].fill(42);
    s.gpr[32].fill(99);
    program(s, {wr(22,1), wr(23,2), wr(22,3), rd(24,31), wr(23,3), rd(24,32), rd(24,32)});
    const auto r = channels.run(20);
    REQUIRE((s.gpr[31] == Spu::Quad{0x8000'0004u, 0, 0, 0}));
    REQUIRE((s.gpr[32] == Spu::Quad{0, 0, 0, 0}));
    REQUIRE(r.reason == Stop::channel_fault && r.retired == 6 && r.pc == 24);
    REQUIRE(channels.fault() && channels.fault()->kind == MfcFault::no_status);
}
void rejects_double_pending_and_unsupported_modes() {
    Memory ram(128);
    Spu s;
    MfcChannels channels(ram, s);
    s.gpr[1][0] = 4;
    s.gpr[2][0] = 2;
    s.gpr[3][0] = 1;
    program(s, {wr(22,1), wr(23,2), wr(23,2), rd(24,30), wr(23,3)});
    auto r = channels.run(10);
    REQUIRE(r.reason == Stop::channel_fault && r.retired == 2 && r.pc == 8);
    REQUIRE(channels.fault() && channels.fault()->kind == MfcFault::unread_status);
    // Retry from after the unsupported second request; the original update is intact.
    s.pc = 12;
    r = channels.run(10);
    REQUIRE(r.reason == Stop::channel_fault && r.retired == 1 && s.gpr[30][0] == 4);
    REQUIRE(channels.fault() && channels.fault()->kind == MfcFault::unsupported_update && channels.fault()->value == 1);
}
void unsupported_direction_and_invalid_encoding() {
    Memory ram(128);
    Spu s;
    MfcChannels channels(ram, s);
    s.gpr[50].fill(0x42);
    program(s, {rd(16,50), wr(24,50), wr(28,50), rd(24,50) | (1u << 14)});
    const auto raw = s.step(); // no channel environment in raw mode
    REQUIRE(raw.reason == Stop::channel_fault && raw.detail == 16 && s.pc == 0);
    for (unsigned pc : {0u, 4u, 8u}) {
        s.pc = pc;
        const auto r = channels.run(1);
        REQUIRE(r.reason == Stop::channel_fault && r.pc == pc && s.pc == pc);
        REQUIRE(channels.fault() && channels.fault()->kind == MfcFault::wrong_channel);
    }
    REQUIRE((s.gpr[50] == Spu::Quad{0x42, 0x42, 0x42, 0x42}));
    s.pc = 12;
    REQUIRE(channels.run(1).reason == Stop::unsupported);
}
void invalid_dma_and_class_leave_destination_intact() {
    Memory ram(128);
    Spu s;
    MfcChannels channels(ram, s);
    parameters(s);
    s.gpr[6][0] = 1;
    s.gpr[7][0] = 0x0042; // GETF not emulated
    s.gpr[8][0] = 0x0001'0040; // nonzero class with a basic GET opcode
    s.gpr[9][0] = 32; // invalid tag (would otherwise alias tag 0)
    ram.write(0x20, 8, 42);
    s.local.write(0x80, 8, 777);
    program(s, {wr(16,1), wr(17,6), wr(18,2), wr(19,3), wr(20,4), wr(21,5), wr(21,7), wr(21,8), wr(20,9)});
    const auto r = channels.run(20);
    REQUIRE(r.reason == Stop::channel_fault && r.retired == 5 && s.pc == 20);
    REQUIRE(channels.fault() && channels.fault()->kind == MfcFault::dma_error && channels.fault()->dma_status == DmaStatus::ram_range);
    for (auto pc : {24u, 28u}) {
        s.pc = pc;
        REQUIRE(channels.run(1).reason == Stop::channel_fault && s.pc == pc);
        REQUIRE(channels.fault() && channels.fault()->kind == MfcFault::unsupported_command);
    }
    s.pc = 32;
    REQUIRE(channels.run(1).reason == Stop::channel_fault && s.pc == 32);
    REQUIRE(channels.fault() && channels.fault()->kind == MfcFault::bad_tag_id);
    REQUIRE(s.local.read(0x80, 8) == 777 && channels.counters().gets == 0);
}
}

int main() {
    get_waits_for_command_and_clears_latches();
    tag_update_masks_at_request_and_read_consumes_status();
    rejects_double_pending_and_unsupported_modes();
    unsupported_direction_and_invalid_encoding();
    invalid_dma_and_class_leave_destination_intact();
    std::cout << "5/5 MFC channel cases passed\n";
}

