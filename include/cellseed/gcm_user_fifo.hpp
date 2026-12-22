#pragma once
#include "cellseed/cpu.hpp"
#include <iosfwd>

namespace cellseed {
// Single monotonic user buffer, no default GCM device. The owner pins both
// nonoverlapping extents for its entire life (no deallocation or remapping).
struct UserFifoWindow {
    std::uint32_t io, bytes, control;
};
struct UserFifoState {
    std::uint32_t get=0, ref=UINT32_MAX, packets=0, nops=0, publishes=0;
};
enum class FifoStatus { ready, invalid_window, control_write, put_range, partial_packet, unsupported_packet };
struct FifoPoll { FifoStatus status; std::uint32_t offset=0, header=0; };
// Validates the whole newly published batch before committing device GET or REF.
// The context's guest-writable CURRENT is not a trusted device pointer.
[[nodiscard]] FifoPoll consume_user_fifo(Memory&,UserFifoWindow,UserFifoState&);
// Standalone homebrew-only profile with a test bootstrap, NOT cellGcmInitBody.
int run_gcm_user_fixture(std::span<const std::uint8_t>,std::uint64_t budget,std::ostream& out,std::ostream& errors);
}
