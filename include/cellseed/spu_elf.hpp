#pragma once

#include "cellseed/cpu.hpp"
#include <optional>

namespace cellseed {
enum class SpuElfStatus {
    ok, not_elf, wrong_ident, wrong_abi, wrong_machine_or_type, bad_program_table,
    bad_section_table, unsupported_section, unsupported_program_header,
    bad_file_range, bad_local_range, bad_alignment, overlapping_segments, bad_entry
};

enum class SpuElfNoteProfile { strict, legacy_fixed32 };

struct SpuElfResult {
    SpuElfStatus status;
    std::uint32_t entry = 0;
    std::optional<unsigned> index{};
    [[nodiscard]] explicit operator bool() const { return status == SpuElfStatus::ok; }
};

[[nodiscard]] std::string_view name(SpuElfStatus status);
// Narrow plaintext, static ELF32 profile. This never updates registers/PC.
// All headers, ranges and entry validation complete before any LS modification.
[[nodiscard]] SpuElfResult load_spu_elf(std::span<const std::uint8_t> file, Memory& local,
    SpuElfNoteProfile profile = SpuElfNoteProfile::strict);
} // namespace cellseed

