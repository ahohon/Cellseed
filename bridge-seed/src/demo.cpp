#include "bridge_seed/demo.hpp"
#include "rsxseed/headless.hpp"

#include <array>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace bridge_seed {
namespace {

constexpr std::uint32_t code_at = 0x40, window_at = 0x180, window_size = 20;
constexpr std::uint32_t width = 3, height = 2;
constexpr std::uint8_t marker = 0xa5;
constexpr std::array guest = {
    0x38a00180u, // li   r5, 0x180       ordinary guest work-area pointer
    0x3cc00008u, // lis  r6, 8
    0x60c61d90u, // ori  r6, r6, 0x1d90 (0x00081d90: two consecutive methods)
    0x90c50000u, // stw  r6, 0(r5)
    0x90850004u, // stw  r4, 4(r5)      host-supplied argument via register, not RAM
    0x38c000f0u, // li   r6, 0xf0       clear RGBA
    0x90c50008u, // stw  r6, 8(r5)
    0x3cc00004u, // lis  r6, 4
    0x60c60050u, // ori  r6, r6, 0x50  (0x00040050: set reference)
    0x90c5000cu, // stw  r6, 12(r5)
    0x3cc01357u, // lis  r6, 0x1357
    0x60c62468u, // ori  r6, r6, 0x2468
    0x90c50010u, // stw  r6, 16(r5)
    0x44000002u  // sc                   stop interpreted by this harness, no HLE
};
static_assert(code_at + guest.size() * 4 < window_at);
}

Demo run(std::uint32_t guest_argb, std::uint64_t cpu_budget, std::uint64_t fifo_budget) {
    cellseed::Memory mem(1024);
    if (!mem.covers(window_at - 1, window_size + 2))
        throw std::runtime_error("test window outside guest RAM");
    for (std::size_t i = 0; i < guest.size(); ++i)
        mem.write(code_at + i*4, 4, guest[i]);
    for (auto addr = window_at - 1; addr <= window_at + window_size; ++addr)
        mem.write(addr, 1, marker);

    cellseed::Ppu ppu;
    ppu.pc = code_at;
    ppu.gpr[4] = guest_argb;
    const auto stop = ppu.run(mem, cpu_budget);
    if (stop.reason != cellseed::Stop::syscall || stop.retired != guest.size() ||
        stop.pc != code_at + (guest.size() - 1)*4)
        throw std::runtime_error("guest did not reach expected stop: " + std::string(cellseed::name(stop.reason)));
    if (mem.read(window_at - 1, 1) != marker || mem.read(window_at + window_size, 1) != marker)
        throw std::runtime_error("guard byte adjacent to FIFO window changed");

    // Snapshot one bounded slice and retain byte order. No fake MMIO, no flip.
    std::vector<std::uint8_t> bytes(window_size);
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::uint8_t>(mem.read(window_at + i, 1));

    rsxseed::RgbaSurface surface(width, height);
    rsxseed::HeadlessSink sink(surface, width * height);  // exactly one clear allowed
    const auto replay = rsxseed::replay_be(bytes, {window_at, window_at, fifo_budget}, sink);
    if (replay.fault != rsxseed::Fault::none)
        throw std::runtime_error(std::string("FIFO rejected window: ") + rsxseed::fault_name(replay.fault));
    if (replay.address != window_at + window_size || replay.words_read != window_size / 4 ||
        replay.methods_written != 3 || sink.pixels_cleared() != width * height || !sink.reference())
        throw std::runtime_error("fixture did not produce the expected set of operations");

    Demo d{stop, replay, std::move(bytes), {}, {}, *sink.reference()};
    d.rgba.reserve(width * height * 4);
    for (std::uint32_t y = 0; y < height; ++y)
        for (std::uint32_t x = 0; x < width; ++x) {
            const auto pixel = surface.at(x, y);
            d.rgba.insert(d.rgba.end(), pixel.begin(), pixel.end());
        }
    std::ostringstream ppm;
    if (!surface.write_ppm(ppm)) throw std::runtime_error("could not serialize PPM");
    d.ppm = ppm.str();
    return d;
}
} // namespace bridge_seed
