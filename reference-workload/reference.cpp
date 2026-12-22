#include "guest_capture.hpp"

#include <charconv>
#include <chrono>
#include <optional>
#include <string_view>

namespace {
using namespace cellseed_guest_fixture;
constexpr std::uint32_t reference_method = 0x0050; // NV406ETCL_SET_REF, not a flip
constexpr std::uint32_t header = (1u << 18) | reference_method;

struct ReferenceSink final : rsxseed::MethodSink {
    std::optional<std::uint32_t> seen;
    rsxseed::WriteResult write(const rsxseed::Method &m) override {
        if (m.subchannel != 0 || m.offset != reference_method || seen.has_value())
            return rsxseed::WriteResult::unsupported_method;
        seen = m.value;
        return rsxseed::WriteResult::ok;
    }
};

// A separate three-instruction homebrew guest writes a complete RSX method packet
// at 0x20. A marker is only committed once replay of the entire snapshot succeeds.
std::vector<std::uint8_t> marker_bytes(std::uint32_t id, std::uint32_t packet = header) {
    cellseed::Memory m(64);
    install(m, 0, std::array{0x90830000u, 0x90a30004u, 0x44000002u}); // stw r4,0(r3); stw r5,4(r3); sc
    poison(m, 0x20, 8);
    cellseed::Ppu ppu;
    ppu.gpr[3]=0x20; ppu.gpr[4]=packet; ppu.gpr[5]=id;
    const auto r=ppu.run(m, 4);
    CHECK(r.reason==cellseed::Stop::syscall && r.pc==8 && r.retired==3);
    return window(m,0x20,8);
}

std::optional<std::uint32_t> reference(const std::vector<std::uint8_t>& b) {
    ReferenceSink sink;
    const auto result=rsxseed::replay_be(b,{0x20,0x20,4},sink);
    if (result.fault != rsxseed::Fault::none || result.methods_written != 1) return {};
    return sink.seen;
}

using Pixels = std::vector<raster_seed::Rgba8>;

std::optional<Pixels> render(bool move, bool reject) {
    auto cap=capture(move);
    if (reject) cap.vertices.clear(); // deliberate invalid draw with no image
    rsx_draw_seed::Options opt{};
    opt.fifo={fifo_destination,fifo_destination,14};
    auto draw=rsx_draw_seed::experiment(cap.commands,cap.vertices,opt);
    if (!draw) {
        CHECK(reject && draw.pixels.empty());
        return {};
    }
    CHECK(!reject && draw.primitives==1 && draw.samples_covered==6 && draw.pixels.size()==16);
    for (unsigned y=0;y<4;++y) for (unsigned x=0;x<4;++x) {
        const bool inside=move ? (x>=1 && x+y<4) : (x+y<3);
        CHECK(draw.pixels[y*4+x]==(inside ? opt.ink : opt.background));
    }
    return std::move(draw.pixels);
}

struct Row { std::uint32_t id, successes, rejected; bool changed; std::int64_t elapsed; };
} // namespace

int main(int argc, char** argv) {
    if (argc==2 && std::string_view(argv[1])=="selftest") {
        CHECK(reference(marker_bytes(0xbeef))==0xbeef);
        CHECK(!reference(marker_bytes(1,header+4)));
        CHECK(!reference(marker_bytes(1,header|0x2000)));
        auto packet=marker_bytes(1);
        packet.resize(4);
        CHECK(!reference(packet));
        auto duplicate=marker_bytes(1);
        const auto second=marker_bytes(2);
        duplicate.insert(duplicate.end(),second.begin(),second.end());
        CHECK(!reference(duplicate));
        std::cout << "marker replay strictness: passed\n";
        return 0;
    }
    if (argc!=3) {
        std::cerr << "usage: reference-workload <rows:1..120000> <alternate|every|double|reject|repeat>\n";
        return 2;
    }
    const std::string_view n=argv[1], mode=argv[2];
    unsigned rows=0;
    const auto [end,error]=std::from_chars(n.data(),n.data()+n.size(),rows);
    if (error!=std::errc{} || end!=n.data()+n.size() || rows<1 || rows>120000 ||
            (mode!="alternate" && mode!="every" && mode!="double" && mode!="reject" && mode!="repeat")) return 2;
    using Clock=std::chrono::steady_clock;
    const auto origin=Clock::now();
    std::vector<Row> events; events.reserve(rows);
    unsigned next_draw=0;
    Pixels pixels(16, rsx_draw_seed::Options{}.background), previous_pixels=pixels;
    for (unsigned i=0;i<rows;++i) {
        unsigned successes=0, rejected=0;
        // First marker anchors both clocks; never claim an interval preceding it.
        unsigned attempts=i==0 || (mode=="alternate" && i%2!=0) ? 0u : (mode=="double" ? 2u : 1u);
        while (attempts--) {
            auto image=render(mode!="repeat" && next_draw%2!=0,mode=="reject");
            if (image) { pixels=std::move(*image); ++successes; ++next_draw; }
            else ++rejected;
        }
        const auto observed=reference(marker_bytes(i));
        CHECK(observed==i);
        const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-origin).count();
        events.push_back({*observed,successes,rejected,pixels!=previous_pixels,elapsed});
        previous_pixels=pixels;
    }
    std::cout << "reference_id,scripted_ns,host_elapsed_ns,successful_draws_since_reference,rejected_draws_since_reference,changed_reference_pixels\n";
    for (auto v:events) std::cout << v.id << ',' << (std::uint64_t{v.id}*1000000000/60)
        << ',' << v.elapsed << ',' << v.successes << ',' << v.rejected << ',' << v.changed << '\n';
    return std::cout ? 0 : 1;
}
