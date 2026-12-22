#include "bridge_seed/demo.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

void check(bool good, const char* text) {
    if (!good) { std::cerr << "FAIL: " << text << '\n'; std::exit(1); }
}
#define CHECK(expression) check((expression), #expression)

template<class F>
void rejects(F fn, std::string_view message) {
    try {
        fn();
        CHECK(false);
    } catch (const std::runtime_error& e) {
        CHECK(std::string_view(e.what()).find(message) != std::string_view::npos);
    }
}
}
int main() {
    // All five words come from actual guest stores into otherwise poisoned RAM.
    const auto d = bridge_seed::run(0x7f2468ac, 14, 5);
    const std::vector<std::uint8_t> window = {0, 8, 0x1d, 0x90, 0x7f, 0x24, 0x68, 0xac,
        0, 0, 0, 0xf0, 0, 4, 0, 0x50, 0x13, 0x57, 0x24, 0x68};
    CHECK(d.window == window);
    CHECK(d.ppu.reason == cellseed::Stop::syscall && d.ppu.retired == 14);
    CHECK(d.fifo.fault == rsxseed::Fault::none && d.fifo.words_read == 5 && d.fifo.methods_written == 3);
    CHECK(d.reference == 0x13572468);
    CHECK(d.rgba.size() == 24);
    std::string expected_ppm = "P6\n3 2\n255\n";
    for (std::size_t p = 0; p < d.rgba.size(); p += 4) {
        CHECK(d.rgba[p] == 0x24 && d.rgba[p+1] == 0x68 && d.rgba[p+2] == 0xac && d.rgba[p+3] == 0x7f);
        expected_ppm += "\x24\x68\xac";
    }
    CHECK(d.ppm == expected_ppm);

    // Check an early PPU stop and a partial FIFO execution are not reported as completion.
    rejects([] { (void)bridge_seed::run(0x7f2468ac, 13, 5); }, "guest did not reach expected stop");
    rejects([] { (void)bridge_seed::run(0x7f2468ac, 14, 4); }, "word budget exhausted");
    std::cout << "bridge: five exact BE words, six exact RGBA pixels, golden PPM and both budgets verified\n";
}
