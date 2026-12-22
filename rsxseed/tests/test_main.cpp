#include "rsxseed/fifo.hpp"
#include "rsxseed/headless.hpp"

#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace rsxseed;
using W = std::uint32_t;
using Bytes = std::vector<std::uint8_t>;

void check(bool good, const char* text) {
    if (!good) { std::cerr << "FAIL: " << text << '\n'; std::exit(1); }
}
#define CHECK(expression) check((expression), #expression)

Bytes capture(std::initializer_list<W> words) {
    Bytes buf;
    for (auto v : words)
        for (auto shift : {24, 16, 8, 0})
            buf.push_back(static_cast<std::uint8_t>(v >> shift));
    return buf;
}

struct Recorder final : MethodSink {
    std::vector<Method> writes;
    WriteResult write(const Method& w) override {
        writes.push_back(w);
        return WriteResult::ok;
    }
};

void packet_order() {
    Recorder sink;
    const auto r = replay_be(capture({0, 0x000868c0, 0x20000012, 0x00020000,
                                     0x400c2100, 0x11223344, 0xa0000000, 3}), {}, sink);
    CHECK(r.fault == Fault::none && r.words_read == 8 && r.methods_written == 5 && r.address == 32);
    CHECK(sink.writes[0].subchannel == 3 && sink.writes[0].offset == 0x08c0);
    CHECK(sink.writes[1].subchannel == 3 && sink.writes[1].offset == 0x08c4);
    CHECK(sink.writes[0].header_address == 4 && sink.writes[0].data_address == 8);
    CHECK(sink.writes[1].value == 0x00020000); // Return-shaped parameters are data.
    for (unsigned i = 2; i < 5; ++i)
        CHECK(sink.writes[i].subchannel == 1 && sink.writes[i].offset == 0x0100);
    CHECK(sink.writes[2].value == 0x11223344);
}

void call_jump_replay() {
    Recorder sink;
    const auto r = replay_be(capture({
        0x00001012,         // 0x1000: call 0x1010
        0x00040050, 0x2222, // 0x1004: second reference
        0x2000101c,         // 0x100c: old jump to final stop
        0x00040050, 0x1111, // 0x1010: first reference
        0x00020000          // 0x1018: return to 0x1004
    }), {0x1000, 0x1000, 7}, sink);
    CHECK(r.fault == Fault::none && r.address == 0x101c && r.methods_written == 2);
    CHECK(sink.writes[0].value == 0x1111 && sink.writes[1].value == 0x2222);
    Recorder second;
    const auto j = replay_be(capture({0xffffffff, 0x0000100d, 0xffffffff}),
                             {0x1000, 0x1004, 1}, second);
    CHECK(j.fault == Fault::none && j.words_read == 1 && j.address == 0x100c);
}

void control_faults() {
    Recorder s;
    CHECK(replay_be(capture({0x20000000}), {0, 0, 10}, s).fault == Fault::word_budget);
    CHECK(replay_be(capture({0x00000002}), {}, s).fault == Fault::nested_call);
    CHECK(replay_be(capture({0x00020000}), {}, s).fault == Fault::orphan_return);
    CHECK(replay_be(capture({0x00000006, 0x0000000d, 0}), {}, s).fault == Fault::unterminated_call);
    CHECK(replay_be(capture({0x00000006}), {}, s).fault == Fault::bad_target); // call EOF
    CHECK(replay_be(capture({0x20000014}), {}, s).fault == Fault::bad_target);
    CHECK(replay_be(capture({0x20000000}), {4, 4, 1}, s).fault == Fault::bad_target);
    CHECK(s.writes.empty());
}

void structural_faults() {
    Recorder s;
    CHECK(replay_be(capture({}), {}, s).fault == Fault::none);
    CHECK(replay_be(Bytes{1,2,3}, {}, s).fault == Fault::bad_window);
    CHECK(replay_be(capture({0}), {0, 1, 200}, s).fault == Fault::bad_window);
    CHECK(replay_be(capture({0}), {1, 1, 200}, s).fault == Fault::bad_window);
    CHECK(replay_be(capture({0, 0}), {0xfffffffcu, 0xfffffffcu, 200}, s).fault == Fault::bad_window);
    CHECK(replay_be(capture({0}), {0xfffffffcu, 0xfffffffcu, 1}, s).address == 0x1'0000'0000);
    CHECK(replay_be(capture({0x00030000}), {}, s).fault == Fault::bad_header);
    CHECK(replay_be(capture({0x80000000}), {}, s).fault == Fault::bad_header);
    CHECK(replay_be(capture({0x00080050, 42}), {}, s).fault == Fault::short_packet);
    CHECK(replay_be(capture({0x00081ffc, 42, 43}), {}, s).fault == Fault::method_wrap);
    CHECK(replay_be(capture({0x00041ffc, 42}), {0, 0, 1}, s).fault == Fault::word_budget);
    CHECK(s.writes.empty());
    CHECK(replay_be(capture({0x00041ffc, 42}), {0, 0, 2}, s).fault == Fault::none);
    CHECK(s.writes.size() == 1 && s.writes[0].offset == 0x1ffc);
}

void surface_and_masks() {
    RgbaSurface surface(2, 1);
    HeadlessSink sink(surface, 4);
    const auto r = replay_be(capture({
        0x00081d90, 0xdd112233, 0xf0, // increasing: color and clear mask
        0x00081d90, 0x99557788, 0x50, // second clear: only R and B
        0x00040050, 0xcafeaffe,
        0x40080100, 0xaabbccdd, 0
    }), {}, sink);
    CHECK(r.fault == Fault::none && sink.reference() == 0xcafeaffe && sink.pixels_cleared() == 4);
    const RgbaSurface::Pixel expected{0x55, 0x22, 0x88, 0xdd};
    CHECK(surface.at(0,0) == expected && surface.at(1,0) == expected);
    std::ostringstream ppm;
    CHECK(surface.write_ppm(ppm));
    CHECK(ppm.str() == "P6\n2 1\n255\n" "\x55\x22\x88\x55\x22\x88");
    try { (void)surface.at(2, 0); CHECK(false); } catch (const std::out_of_range&) {}
    try { (void)RgbaSurface(0, 1); CHECK(false); } catch (const std::invalid_argument&) {}
    try { (void)RgbaSurface(1, 4097); CHECK(false); } catch (const std::invalid_argument&) {}
}

void deliberate_sink_faults() {
    RgbaSurface s(2, 1);
    HeadlessSink h(s, 1);
    const auto color_clear = capture({0x00081d90, 0xffaa00ff, 0xf0});
    const auto r = replay_be(color_clear, {}, h);
    CHECK(r.fault == Fault::sink_work_limit && r.address == 8 && r.word == 0xf0);
    CHECK(r.methods_written == 1 && h.pixels_cleared() == 0);
    const RgbaSurface::Pixel zero{};
    CHECK(s.at(0,0) == zero);
    CHECK(replay_be(capture({0x00041d94, 1}), {}, h).fault == Fault::unsupported_value);
    CHECK(replay_be(capture({0x00042100, 0}), {}, h).fault == Fault::unsupported_method);
    CHECK(replay_be(capture({0x00041d98, 1}), {}, h).fault == Fault::unsupported_method);
    HeadlessSink fresh(s);
    CHECK(replay_be(capture({0x00041d94, 0xf0}), {}, fresh).fault == Fault::unsupported_value);
    CHECK(replay_be(capture({0x00041d94, 0}), {}, fresh).fault == Fault::none);
    CHECK(s.at(1,0) == zero);
}
} // namespace

int main() {
    packet_order(); call_jump_replay(); control_faults(); structural_faults();
    surface_and_masks(); deliberate_sink_faults();
    std::cout << "6 RSXSeed test groups passed\n";
}
