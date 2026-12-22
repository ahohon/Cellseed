#include "cellseed/dma.hpp"

namespace cellseed {
std::string_view name(DmaStatus status) {
    switch (status) {
    case DmaStatus::ok: return "ok";
    case DmaStatus::bad_direction: return "bad-direction";
    case DmaStatus::bad_size: return "bad-size";
    case DmaStatus::bad_alignment: return "bad-alignment";
    case DmaStatus::ram_range: return "ram-range";
    case DmaStatus::local_range: return "local-store-range";
    case DmaStatus::aliased_memory: return "aliased-memory";
    }
    return "unknown";
}

DmaResult mfc_transfer(Memory& ram, Spu& spu, DmaRequest req) noexcept {
    const bool get = req.direction == DmaDirection::get;
    if (!get && req.direction != DmaDirection::put) return {DmaStatus::bad_direction, 0};

    const bool short_size = req.size == 1 || req.size == 2 || req.size == 4 || req.size == 8;
    const bool quad_size = req.size >= 16 && req.size <= mfc_max_transfer && req.size % 16 == 0;
    if (!short_size && !quad_size) return {DmaStatus::bad_size, 0};
    const auto alignment = short_size ? req.size : 16u;
    if (((req.ea ^ req.lsa) & 15u) != 0 || (req.lsa & (alignment - 1u)) != 0) {
        return {DmaStatus::bad_alignment, 0};
    }
    if (&ram == &spu.local) return {DmaStatus::aliased_memory, 0};
    if (!ram.covers(req.ea, req.size)) return {DmaStatus::ram_range, 0};
    // Reject invalid ranges before copying: never mask an LSA or wrap at 256 KiB.
    if (req.lsa >= Spu::local_size || req.size > Spu::local_size - req.lsa ||
        !spu.local.covers(req.lsa, req.size)) {
        return {DmaStatus::local_range, 0};
    }
    if (get) {
        if (!spu.local.copy_from(req.lsa, ram, req.ea, req.size)) return {DmaStatus::local_range, 0};
    } else {
        if (!ram.copy_from(req.ea, spu.local, req.lsa, req.size)) return {DmaStatus::ram_range, 0};
    }
    return {DmaStatus::ok, req.size};
}
} // namespace cellseed

