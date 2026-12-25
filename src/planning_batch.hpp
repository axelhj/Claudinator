#pragma once

#include "neighbourhood.hpp"
#include "grid.hpp"

#include <algorithm>
#include <atomic>
#include <future>
#include <thread>
#include <unordered_set>

namespace town {

// The caller owns one output slot per input and merges in the original order.
// Share the work between a few workers even when some routes are hard to fit.
template<class Work>
void planBatch(std::size_t count, Work work) {
    std::atomic_size_t next = 0;
    const auto run = [&] {
        for (;;) {
            const auto begin = next.fetch_add(16, std::memory_order_relaxed);
            if (begin >= count) break;
            for (auto i = begin; i < std::min(count, begin + 16); ++i) work(i);
        }
    };
    const auto workers = std::min<std::size_t>({4, std::thread::hardware_concurrency(), 1 + count/128});
    std::vector<std::future<void>> tasks;
    for (std::size_t i = 1; i < workers; ++i) tasks.push_back(std::async(std::launch::async, run));
    run();
    for (auto& task : tasks) task.get();
}

// Conservative occupied bins for fast rejection during rural path searches.
// Include the irregular boundary noise and the whole starting ring.
class HoodCoverage {
public:
    void include(const std::vector<Neighbourhood>& hoods) {
        for (; indexed_ < hoods.size(); ++indexed_) {
            const auto& hood = hoods[indexed_];
            const double radius = indexed_ ? 1.5 * hood.reach : kRingMaxRadius + kPastRing;
            const auto lo = bin(hood.centre-radius), hi = bin(hood.centre+radius);
            for (int z=lo.y; z<=hi.y; ++z) for (int x=lo.x; x<=hi.x; ++x)
                occupied_.insert(grid::pack(x,z));
        }
    }
    bool near(glm::dvec2 p) const {
        const auto key = bin(p);
        return occupied_.contains(grid::pack(key.x,key.y));
    }
private:
    static glm::ivec2 bin(glm::dvec2 p) { return glm::ivec2(glm::floor(p/512.)); }
    std::unordered_set<std::uint64_t> occupied_;
    std::size_t indexed_ = 0;
};

} // namespace town
