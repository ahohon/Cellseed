#include "rsx_draw_seed/draw.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
std::vector<std::uint8_t> read_snapshot(const char* path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot open snapshot");
    const auto n = in.tellg();
    if (n < 0 || n > std::streamoff{rsxseed::max_input_bytes}) throw std::runtime_error("invalid snapshot size");
    std::vector<std::uint8_t> out(static_cast<std::size_t>(n));
    in.seekg(0);
    if (!in || (!out.empty() && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()))))
        throw std::runtime_error("short snapshot read");
    if (in.peek() != std::char_traits<char>::eof() || in.bad()) throw std::runtime_error("snapshot changed while reading");
    return out;
}
}
int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "usage: rsx-draw FIFO-BE.bin VERTICES-BE.bin\n";
        return 1;
    }
    try {
        const auto fifo = read_snapshot(argv[1]), vertices = read_snapshot(argv[2]);
        const rsx_draw_seed::Options opt{};
        const auto r = rsx_draw_seed::experiment(fifo, vertices, opt);
        if (!r) {
            std::cerr << "draw rejected: " << r.error << "; FIFO address=0x" << std::hex << r.fifo.address << '\n';
            return 2;
        }
        std::cout << "SYNTHETIC RSX COMMAND STUDY, SOFTWARE RASTER ONLY\n"
                  << "scopes=" << r.primitives << " vertices=" << r.vertices
                  << " sampled=" << r.samples_examined << " covered=" << r.samples_covered << '\n';
        std::cout << "rgba8=" << std::hex << std::setfill('0');
        for (const auto p : r.pixels) {
            for (const auto b : {p.r,p.g,p.b,p.a})
                std::cout << std::setw(2) << unsigned{b};
        }
        std::cout << '\n';
        return std::cout.flush() ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "rsx-draw: " << e.what() << '\n';
        return 1;
    }
}
