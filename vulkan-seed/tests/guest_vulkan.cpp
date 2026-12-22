#include "guest_capture.hpp"
#include "guest_draws.hpp"
#include <utility>
#include <string_view>

namespace {
using namespace cellseed_guest_fixture;
struct Scene {
    const char* name;
    Capture cap;
    unsigned io_base;
    unsigned golden_mask; // bit (4*y+x), ink vs transparent black
    unsigned scopes;
};

void run(Scene scene, bool cpu, const char* vs, const char* fs) {
    auto& [fifo,coords]=scene.cap;
    rsx_draw_seed::Options opt;
    opt.fifo = {scene.io_base,scene.io_base,fifo.size()/4};
    const auto result=rsx_draw_seed::experiment(fifo,coords,opt);
    CHECK(result && result.pixels.size()==16 && result.primitives==scene.scopes);
    CHECK(result.scopes.size()==scene.scopes && result.vertices==3*scene.scopes);
    auto draws=vulkan_seed::guest_draws(result,opt);
    CHECK(draws.size()==scene.scopes);
    const auto frame=vulkan_seed::render_draws(draws,cpu,vs,fs);
    for (unsigned i=0;i<16;++i) {
        const auto expected=(scene.golden_mask & (1u<<i)) ? opt.ink : opt.background;
        CHECK(result.pixels[i]==expected && frame.pixels[i]==expected);
    }
    std::cout << "guest-vulkan variant=" << scene.name << " device=" << frame.device
              << " verified=16/16 pixels\n";
    // Changing the last VB_VERTEX_BATCH to an unknown method must leave no
    // previously validated geometry or scope for the bridge to draw.
    fifo.at(fifo.size()-14)=0x1f;
    const auto rejected=rsx_draw_seed::experiment(fifo,coords,opt);
    CHECK(!rejected && rejected.decoded_vertices.empty() && rejected.scopes.empty() && rejected.pixels.empty());
    bool bridge_rejected=false;
    try { (void)vulkan_seed::guest_draws(rejected,opt); }
    catch (const std::invalid_argument&) { bridge_rejected=true; }
    CHECK(bridge_rejected);
}
} // namespace

int main(int argc, char** argv) {
    const bool cpu=argc==4 && std::string_view(argv[1])=="--require-cpu";
    if (argc!=(cpu?4:3)) {
        std::cerr << "usage: guest-vulkan [--require-cpu] vert.spv frag.spv\n";
        return 2;
    }
    const auto vs=argv[cpu?2:1], fs=argv[cpu?3:2];
    try {
        run({"original",capture(false),fifo_destination,0x137,1},cpu,vs,fs);
        run({"shifted",capture(true),fifo_destination,0x26e,1},cpu,vs,fs);
        run({"clipped",capture_scissor(false,0x00020001,0x00020000),scissor_fifo_destination,0x026,1},cpu,vs,fs);
        // Same geometry; combine bounded straight-line snapshots, no MMIO.
        // First scope writes (0,0), second scope may write only (1,0),(2,0),(1,1).
        auto first=capture_scissor(false,0x00010000,0x00010000);
        const auto second=capture_scissor(false,0x00020001,0x00020000);
        CHECK(first.vertices==second.vertices);
        first.commands.insert(first.commands.end(),second.commands.begin(),second.commands.end());
        run({"two-scissors",std::move(first),scissor_fifo_destination,0x027,2},cpu,vs,fs);
        run({"empty-scissor",capture_scissor(false,0x00000002,0xffff0000),scissor_fifo_destination,0,1},cpu,vs,fs);
        // A noncanonical host rectangle must fail; no silent expansion/copy
        // from the software image to hide a lost draw state.
        const vulkan_seed::Triangle bad{{},{-1,0,2,2}};
        bool refused=false;
        try { (void)vulkan_seed::render_draws({&bad,1},cpu,vs,fs); }
        catch (const std::invalid_argument&) { refused=true; }
        CHECK(refused);
    } catch (const std::exception& e) {
        std::cerr << "guest-vulkan: " << e.what() << '\n';
        return 1;
    }
}
