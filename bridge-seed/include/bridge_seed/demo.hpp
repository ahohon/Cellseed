#ifndef BRIDGE_SEED_DEMO_HPP
#define BRIDGE_SEED_DEMO_HPP

#include <cstdint>
#include <string>
#include <vector>

#include "cellseed/cpu.hpp"
#include "rsxseed/fifo.hpp"

namespace bridge_seed {

struct Demo {
    cellseed::Result ppu;
    rsxseed::FifoResult fifo;
    std::vector<std::uint8_t> window;
    std::vector<std::uint8_t> rgba;
    std::string ppm;
    std::uint32_t reference;
};

// Bounded handoff in this synthetic harness. Neither budget controls real GPU.
Demo run(std::uint32_t guest_argb, std::uint64_t cpu_budget = 64,
         std::uint64_t fifo_budget = 64);
}
#endif
