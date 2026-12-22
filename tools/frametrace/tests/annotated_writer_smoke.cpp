#include "../include/guest_flip_trace.hpp"
#include <chrono>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
int main() {
    cellseed::GuestFlipTrace mixed(2);
    mixed.note_guest_flip(8);
    mixed.note_guest_flip(9, false);
    std::ostringstream untouched;
    if (mixed.write_csv(untouched) || !untouched.str().empty()) return 1;
    cellseed::GuestFlipTrace annotated(3);
    annotated.note_guest_flip(1, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    annotated.note_guest_flip(2, false);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    annotated.note_guest_flip(3, true);
    std::ostringstream out;
    if (!annotated.write_csv(out) || out.str().find("draw_since_previous_flip\n") == std::string::npos) return 2;
    std::cout << out.str();
}
