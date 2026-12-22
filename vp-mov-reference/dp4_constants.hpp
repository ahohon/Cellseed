#pragma once
#include "vp.hpp"
namespace vp_mov {
// Narrow canonical GCM parameter-block capture: exactly four contiguous
// float4 registers addressed by one 17-word or four 5-word increasing
// SET_TRANSFORM_CONSTANT_LOAD (0x1efc) packets (no other methods).
struct MatrixConstants {
    unsigned first=0;
    std::array<std::uint32_t,16> words{};
    ConstantBank bank() const;
    static MatrixConstants decode(Bytes fifo);
};
}
