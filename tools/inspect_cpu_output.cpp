// Standalone read-only observer for twelve pinned plaintext ELF fixtures.
// No guest hooks, forced flush, or host filesystem mapping. The Python driver
// checks the ELF identity and compares the ordinary CLI to this split run.
#include "cellseed/elf.hpp"
#include "cellseed/lv2.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace cellseed;

int main(int argc, char** argv) try {
    if (argc != 2) throw std::runtime_error("expected a pinned ELF basename");
    const std::string file = argv[1];
    // Instruction after the bl .fopen in each .main. r3 holds the FILE*.
    const unsigned after_open = file == "ppu_branch.ppu.elf" ? 0x10650 :
                                file == "ppu_integer_compare.ppu.elf" ? 0x106ac :
                                file == "ppu_integer_shift.ppu.elf" ? 0x106b0 :
                                file == "ppu_integer_logical.ppu.elf" ? 0x106b0 :
                                file == "ppu_integer_rotate.ppu.elf" ? 0x106b4 :
                                file == "ppu_integer_arithmetic.ppu.elf" ? 0x1070c :
                                file == "ppu_float_load.ppu.elf" ? 0x10650 :
                                file == "ppu_float_store.ppu.elf" ? 0x10654 :
                                file == "ppu_float_compare.ppu.elf" ? 0x10844 :
                                file == "ppu_float_arithmetic.ppu.elf" ? 0x1084c :
                                file == "ppu_float_conversion.ppu.elf" ? 0x10848 : 0;
    const bool vpu = file == "ppu_vpu.ppu.elf";
    if (!after_open && !vpu) throw std::runtime_error("unknown fixture");
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() <= 0 || in.tellg() > 200000) throw std::runtime_error("invalid input");
    std::vector<std::uint8_t> data(static_cast<std::size_t>(in.tellg()));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(data.data()), data.size())) throw std::runtime_error("short read");
    Memory mem(32u << 20);
    auto elf = load_elf(data, mem, {.cell_thread=true});
    if (!elf || !elf.tls) throw std::runtime_error("invalid TLS image");
    Ppu cpu;
    Lv2Process proc(elf.tls);
    if (!proc.enable_ram_output() || !proc.imports().bind(data, mem, true).empty() ||
        !mem.map_main_stack()) throw std::runtime_error("cannot set up process");
    cpu.pc = elf.entry;
    cpu.gpr[1] = Memory::initial_sp;
    cpu.gpr[2] = elf.toc;
    cpu.gpr[7] = CellTls::thread;
    cpu.gpr[8] = elf.tls->va;
    cpu.gpr[9] = elf.tls->filesz;
    cpu.gpr[10] = elf.tls->memsz;
    cpu.gpr[11] = elf.environment;
    cpu.gpr[12] = 0x100000;
    const std::array<std::string_view,1> args{file};
    if (!install_entry_arguments(cpu,mem,args,{})) throw std::runtime_error("argv");
    if (vpu) {
        const auto result=proc.run(cpu,mem,50'000'000);
        std::cout << "stop=" << name(result.cpu.reason) << " pc=0x" << std::hex << result.cpu.pc
                  << " opcode=0x" << result.cpu.opcode << std::dec << " retired=" << result.cpu.retired << '\n';
        proc.ram_output()->print_capture(std::cout);
        constexpr char hex[]="0123456789abcdef";
        std::cout << "tty_hex=";
        for (auto byte:proc.tty()) {
            if (byte.channel != 0) throw std::runtime_error("unexpected TTY channel");
            std::cout << hex[byte.value>>4] << hex[byte.value&15];
        }
        std::cout << '\n';
        return 0;
    }
    std::uint64_t total = 0;
    while (cpu.pc != after_open) {
        const auto step = proc.run(cpu,mem,1);
        if (step.cpu.reason != Stop::budget || step.cpu.retired != 1 || ++total > 10000)
            throw std::runtime_error("fopen return not reached");
    }
    const auto fp = cpu.gpr[3];
    if (!fp || !proc.ram_output()->live()) throw std::runtime_error("no stream");
    const auto budget = file == "ppu_integer_rotate.ppu.elf" || file == "ppu_integer_arithmetic.ppu.elf" || file == "ppu_float_arithmetic.ppu.elf"
                            ? 150'000'000u : 50'000'000u;
    const auto result = proc.run(cpu,mem,budget-total);
    std::cout << "stop=" << name(result.cpu.reason) << " pc=0x" << std::hex << result.cpu.pc
              << std::dec << " retired=" << total+result.cpu.retired << '\n';
    proc.ram_output()->print_capture(std::cout);
    // These binaries' .fflush loads the fd at +4, base at +8 and cursor
    // at +16. Never treat a closed stream or an unmapped range as data.
    if (!proc.ram_output()->live()) {
        std::cout << "pending_hex=\n";
        return 0;
    }
    if (mem.data_prefix(fp,20,false)!=20 || mem.read(fp+4,2)!=3)
        throw std::runtime_error("unexpected stream layout");
    const auto begin = mem.read(fp+8,4), end = mem.read(fp+16,4);
    if (!begin || end<begin || end-begin>65536 || mem.data_prefix(begin,end-begin,false)!=end-begin)
        throw std::runtime_error("invalid pending range");
    constexpr char digits[]="0123456789abcdef";
    std::cout << "pending_hex=";
    for (auto p=begin; p<end; ++p) {
        auto b=mem.read(p,1);
        std::cout << digits[b>>4] << digits[b&15];
    }
    std::cout << '\n';
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
