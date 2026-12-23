#pragma once

#include "cellseed/cpu.hpp"
#include <optional>
#include <string>

namespace cellseed {
// Single-thread fixture ABI, not a general OS memory layout. Reserved only in
// cell_thread mode. The TLS image lives at an aligned guest address; r13 is
// committed by the import, not by the ELF loader. Leave room before the data.
struct CellTls {
    static constexpr std::uint32_t region=0x1fd0000, end=0x1fe0000, data=region+0x1000;
    static constexpr std::uint32_t tp=data+0x7000, thread=1;
    std::uint32_t va=0, filesz=0, memsz=0;
};
struct ElfOptions {
    bool elf_v1_descriptor = false;
    bool cell_thread = false;
    bool cell_explicit_process_parameters = false; // opt-in bounded 64 KiB primary-stack profile
    bool cell_sparse_image = false; // opt-in bounded non-executable PSL1GHT high static data
    bool cell_psl1ght_process_parameters = false; // opt-in SDK 090 32-byte primary record
};
struct CellProcessParameters {
    std::uint32_t version=0, sdk_version=0, primary_prio=0, primary_stacksize=0, malloc_pagesize=0;
};
struct ElfResult {
    std::uint64_t entry = 0, toc = 0, environment = 0;
    std::string error;
    std::optional<CellTls> tls{};
    std::optional<CellProcessParameters> process_parameters{};
    [[nodiscard]] explicit operator bool() const { return error.empty(); }
};

// Generic plaintext PPC64 ET_EXEC loader for synthetic and homebrew tests.
// Does not load PS3 packages, firmware, or encrypted executables.
[[nodiscard]] ElfResult load_elf(std::span<const std::uint8_t> data, Memory& memory, ElfOptions options = {});
}  // namespace cellseed

