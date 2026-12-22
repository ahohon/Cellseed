#ifndef CELLSEED_GUEST_FLIP_TRACE_HPP
#define CELLSEED_GUEST_FLIP_TRACE_HPP
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <optional>
#include <stdexcept>
#include <vector>

// Single renderer/presenter thread only. Construct outside timed gameplay,
// call on *one* new guest frame at the chosen boundary, dump after capture.
// Stores at most capacity events; refuses to emit a truncated trace.
namespace cellseed {
class GuestFlipTrace {
    struct Event {
        std::uint64_t frame;
        std::chrono::nanoseconds::rep ns;
        std::optional<bool> draw;
    };
    using Clock = std::chrono::steady_clock;
    const std::size_t capacity_;
    std::vector<Event> events_;
    const Clock::time_point epoch_;
    bool overflow_ = false;
public:
    explicit GuestFlipTrace(std::size_t capacity)
        : capacity_(capacity), epoch_(Clock::now()) {
        if (capacity < 2) throw std::invalid_argument("need at least two frame events");
        events_.reserve(capacity);
    }
    void note_guest_flip(std::uint64_t guest_frame_id,
                         std::optional<bool> draw_since_previous_flip = std::nullopt) {
        if (events_.size() == capacity_) { overflow_ = true; return; }
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                            Clock::now() - epoch_).count();
        events_.push_back(Event{guest_frame_id, ns, draw_since_previous_flip});
    }
    bool write_csv(std::ostream& out) const {
        if (overflow_ || events_.size() < 2) return false;
        const bool annotated = events_.front().draw.has_value();
        for (const auto& event : events_)
            if (event.draw.has_value() != annotated) return false;
        out << "frame_id,host_monotonic_ns";
        if (annotated) out << ",draw_since_previous_flip";
        out << '\n';
        for (const auto& event : events_) {
            out << event.frame << ',' << event.ns;
            if (annotated) out << ',' << (*event.draw ? '1' : '0');
            out << '\n';
        }
        out.flush();
        return static_cast<bool>(out);
    }
};
}
#endif
