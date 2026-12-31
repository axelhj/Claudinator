#pragma once

#include <atomic>
#include <memory>

namespace town {
namespace province { class Continent; }

class Survey {
public:
    enum class Phase { Coast, Roads, Villages, Rail, Tracks, Parks, Water, Services, Stations, Ready };
    struct Aborted {};
    std::shared_ptr<const province::Continent> continent;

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

}
