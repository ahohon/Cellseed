#include "../include/guest_flip_trace.hpp"
#include <chrono>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>

int main() {
    try { cellseed::GuestFlipTrace bad(1); return 1; } catch (const std::invalid_argument&) {}
    cellseed::GuestFlipTrace trace(2);
    std::ostringstream too_short;
    if (trace.write_csv(too_short) || !too_short.str().empty()) return 2;
    trace.note_guest_flip(80);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    trace.note_guest_flip(81);
    if (!trace.write_csv(std::cout)) return 3;
    trace.note_guest_flip(82);
    std::ostringstream partial;
    if (trace.write_csv(partial) || !partial.str().empty()) return 4;
    return 0;
}
