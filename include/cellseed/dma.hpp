#pragma once

#include "cellseed/cpu.hpp"

namespace cellseed {
enum class DmaDirection { get, put };
enum class DmaStatus { ok, bad_direction, bad_size, bad_alignment, ram_range, local_range, aliased_memory };

inline constexpr std::uint32_t mfc_max_transfer = 16 * 1024;
struct DmaRequest {
    DmaDirection direction;
    std::uint64_t ea;   // effective address in the prototype's flat guest RAM
    std::uint32_t lsa;  // offset into this SPU's local store
    std::uint32_t size;
};
struct DmaResult {
    DmaStatus status;
    std::uint32_t transferred;
    [[nodiscard]] explicit operator bool() const { return status == DmaStatus::ok; }
};

[[nodiscard]] std::string_view name(DmaStatus status);
// Synchronous nonzero GET/PUT, not the SPU MFC channel protocol.
// A rejected command copies no bytes. The two memory objects must be distinct.
[[nodiscard]] DmaResult mfc_transfer(Memory& ram, Spu& spu, DmaRequest req) noexcept;
} // namespace cellseed

