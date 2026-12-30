#pragma once

#include <atomic>

namespace town {

// Speculative geography runs independently of the visible world. The
// requesting map or journey can relinquish the job between survey passes.
// Only finished immutable plans are ever published.
class Survey {
public:
    enum class Phase { Coast, Roads, Villages, Rail, Tracks, Parks, Water, Services, Stations, Ready };
    struct Aborted {};

    Phase phase() const { return phase_.load(std::memory_order_relaxed); }
    bool cancelled() const { return cancelled_.load(std::memory_order_relaxed); }
    void cancel() { cancelled_.store(true,std::memory_order_relaxed); }
    void check() const {
        if (cancelled()) throw Aborted{};
    }
    void advance(Phase next) {
        check();
        phase_.store(next,std::memory_order_relaxed);
    }
private:
    std::atomic<Phase> phase_{Phase::Coast};
    std::atomic_bool cancelled_{false};
};

} // namespace town
