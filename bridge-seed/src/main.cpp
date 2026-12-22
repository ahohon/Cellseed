#include "bridge_seed/demo.hpp"

#include <charconv>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

std::uint32_t color(std::string_view s) {
    if (s.size() != 10 || s.substr(0, 2) != "0x")
        throw std::invalid_argument("color must be written as 0xAARRGGBB");
    s.remove_prefix(2);
    std::uint32_t c{};
    const auto end = s.data() + s.size();
    const auto r = std::from_chars(s.data(), end, c, 16);
    if (r.ec != std::errc{} || r.ptr != end)
        throw std::invalid_argument("invalid hexadecimal color");
    return c;
}

template <class Range>
void as_hex(const Range& bytes) {
    std::cout << std::hex << std::setfill('0');
    for (const auto value : bytes)
        std::cout << std::setw(2) << static_cast<unsigned>(static_cast<unsigned char>(value));
    std::cout << std::dec << '\n';
}
}
int main(int argc, char** argv) {
    if (argc > 2) {
        std::cerr << "usage: bridge-demo [0xAARRGGBB]\n";
        return 1;
    }
    try {
        const auto d = bridge_seed::run(argc == 1 ? 0x7f2468acu : color(argv[1]));
        std::cout << "SYNTHETIC PPU-TO-HEADLESS DEMO, NOT PS3 GAMEPLAY\n"
                  << "guest_retired=" << d.ppu.retired << "\nfifo_methods=" << d.fifo.methods_written
                  << "\nreference=" << std::hex << d.reference << std::dec << "\nfifo_be=";
        as_hex(d.window);
        std::cout << "rgba8=";
        as_hex(d.rgba);
        std::cout << "ppm=";
        as_hex(d.ppm);
        return std::cout.flush() ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "bridge-demo: " << e.what() << '\n';
        return 1;
    }
}
