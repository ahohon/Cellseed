#pragma once

#include <cstdint>
#include <iosfwd>

namespace cellseed {
int demo_scheduler(std::uint64_t quantum, std::ostream& out, std::ostream& error);
}

