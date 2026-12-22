#include "guest_capture.hpp"
namespace {
using namespace cellseed_guest_fixture;
void guest_to_rgba(bool move_edge) {
    auto [commands, vertices] = capture(move_edge);
    rsx_draw_seed::Options opt{};
    opt.fifo = {fifo_destination,fifo_destination,14};
    const auto drawn = rsx_draw_seed::experiment(commands, vertices, opt);
    CHECK(drawn && drawn.vertices == 3 && drawn.primitives == 1 && drawn.samples_covered == 6);
    CHECK(drawn.fifo.words_read == 14 && drawn.fifo.address == fifo_destination + fifo.size()*4);
    CHECK(drawn.pixels.size() == 16);
    for (unsigned y=0; y<4; ++y)
        for (unsigned x=0; x<4; ++x) {
            const bool inside = !move_edge ? (x+y < 3) : (x >= 1 && x+y < 4);
            CHECK(drawn.pixels[y*4+x] == (inside ? opt.ink : opt.background));
        }
}
void guest_scissor_rgba() {
    auto [packet,vertices]=capture_scissor(false,0x00020001,0x00020000);
    constexpr auto start=scissor_fifo_destination;
    rsx_draw_seed::Options opt{};
    opt.fifo={start,start,17};
    const auto drawn=rsx_draw_seed::experiment(packet,vertices,opt);
    CHECK(drawn && drawn.samples_examined==4 && drawn.samples_covered==3);
    CHECK(drawn.fifo.words_read==17 && drawn.fifo.address==fifo_destination+fifo.size()*4);
    for (unsigned i=0;i<16;++i)
        CHECK(drawn.pixels.at(i)==((i==1 || i==2 || i==5) ? opt.ink : opt.background));
}
} // namespace

int main() {
    guest_scissor_rgba();
    guest_to_rgba(false);
    guest_to_rgba(true);
    std::cout << "PPU guest draw: 71 guest instructions, 56 FIFO bytes + 48 vertex bytes, two exact RGBA images; 4-instruction PPU scissor slice -> third golden\n";
}
