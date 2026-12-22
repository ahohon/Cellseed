#include "rsxseed/fifo.hpp"
#include "rsxseed/headless.hpp"

#include <charconv>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <streambuf>
#include <stdexcept>
#include <string_view>

namespace {

class Printer final : public rsxseed::MethodSink {
    rsxseed::WriteResult write(const rsxseed::Method& m) override {
        std::cout << "header=0x" << std::hex << m.header_address
                  << " data=0x" << m.data_address
                  << " subchannel=" << std::dec << unsigned{m.subchannel}
                  << " method=0x" << std::hex << std::setw(4) << std::setfill('0') << m.offset
                  << " value=0x" << std::setw(8) << m.value << '\n';
        return std::cout ? rsxseed::WriteResult::ok : rsxseed::WriteResult::work_limit;
    }
};

template<class T>
T number(std::string_view s) {
    int radix = 10;
    if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s.remove_prefix(2);
        radix = 16;
    }
    if (s.empty()) throw std::invalid_argument("expected nonnegative integer (or 0x hex)");
    T v{};
    const auto* end = s.data() + s.size();
    auto r = std::from_chars(s.data(), end, v, radix);
    if (r.ec != std::errc{} || r.ptr != end)
        throw std::invalid_argument("expected an in-range nonnegative integer (or 0x hex)");
    return v;
}

std::vector<std::uint8_t> load(const char* path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("cannot open FIFO input");
    const auto n = in.tellg();
    if (n < 0 || n > std::streamoff{rsxseed::max_input_bytes})
        throw std::runtime_error("cannot size FIFO input or exceeds 16 MiB");
    auto data = std::vector<std::uint8_t>(static_cast<std::size_t>(n));
    in.seekg(0);
    if (!data.empty() &&
        !in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())))
        throw std::runtime_error("could not read complete FIFO");
    if (in.peek() != std::char_traits<char>::eof() || in.bad())
        throw std::runtime_error("input changed while reading");
    return data;
}

rsxseed::FifoConfig config(int argc, char** argv, int first) {
    if (argc > first + 3) throw std::invalid_argument("too many arguments");
    rsxseed::FifoConfig c;
    if (argc > first) c.io_base = number<std::uint32_t>(argv[first]);
    c.entry = argc > first + 1 ? number<std::uint32_t>(argv[first + 1]) : c.io_base;
    if (argc > first + 2) c.word_budget = number<std::uint64_t>(argv[first + 2]);
    // CLI ceiling; the library caller can explicitly choose their own cap.
    if (c.word_budget > 20'000'000) throw std::invalid_argument("CLI word budget exceeds 20000000");
    return c;
}

int report(const rsxseed::FifoResult& r) {
    if (r.fault == rsxseed::Fault::none) {
        std::cerr << "completed: read " << r.words_read << " words, wrote "
                  << r.methods_written << " methods\n";
        return 0;
    }
    std::cerr << "FIFO: " << rsxseed::fault_name(r.fault) << " at 0x" << std::hex << r.address
              << " (word 0x" << r.word << ")" << std::dec
              << " after " << r.methods_written << " method writes\n";
    return 2;
}

class FileBuffer final : public std::streambuf {
public:
    explicit FileBuffer(std::FILE* file) : file_(file) {}
private:
    std::streamsize xsputn(const char* bytes, std::streamsize n) override {
        return static_cast<std::streamsize>(std::fwrite(bytes, 1, static_cast<std::size_t>(n), file_));
    }
    int_type overflow(int_type value) override {
        if (traits_type::eq_int_type(value, traits_type::eof())) return traits_type::not_eof(value);
        return (std::fputc(static_cast<unsigned char>(traits_type::to_char_type(value)), file_) == EOF)
            ? traits_type::eof() : value;
    }
    std::FILE* file_;
};

void export_ppm(const rsxseed::RgbaSurface& surface, const char* path) {
    // Refuse to overwrite any existing path, including aliases of the input.
    const auto close_file = [](std::FILE* f) { std::fclose(f); };
    std::unique_ptr<std::FILE, decltype(close_file)> file(std::fopen(path, "wbx"), close_file);
    if (!file) throw std::runtime_error("cannot exclusively create output PPM; choose a new writable path");
    FileBuffer buf(file.get());
    std::ostream out(&buf);
    const bool emitted = surface.write_ppm(out);
    const int close = std::fclose(file.release());
    if (!emitted || close != 0) throw std::runtime_error("output PPM could not be completed");
}

void usage() {
    std::cerr << "Usage:\n  rsx-replay inspect CAPTURE.bin [BASE [ENTRY [WORD_BUDGET]]]\n"
                 "  rsx-replay render CAPTURE.bin OUT.ppm WIDTH HEIGHT [BASE [ENTRY [WORD_BUDGET]]]\n";
}
} // namespace

int main(int argc, char** argv) {
    using namespace rsxseed;
    if (argc < 2) { usage(); return 1; }
    try {
        const auto mode = std::string_view(argv[1]);
        if (mode == "--help") { usage(); return 0; }
        if (mode == "inspect" && argc >= 3) {
            auto c = config(argc, argv, 3);
            Printer sink;
            const auto r = replay_be(load(argv[2]), c, sink);
            if (!std::cout.flush()) throw std::runtime_error("could not write decoded methods");
            return report(r);
        }
        if (mode == "render" && argc >= 6) {
            auto c = config(argc, argv, 6);
            const auto width = number<std::uint32_t>(argv[4]);
            const auto height = number<std::uint32_t>(argv[5]);
            auto bytes = load(argv[2]);
            RgbaSurface surface(width, height);
            HeadlessSink sink(surface);
            auto result = replay_be(bytes, c, sink);
            if (result.fault != Fault::none) return report(result);
            export_ppm(surface, argv[3]);
            return report(result);
        }
        usage();
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "rsx-replay: " << e.what() << '\n';
        return 1;
    }
}
