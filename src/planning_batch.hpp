#pragma once

#include "neighbourhood.hpp"
#include "grid.hpp"

#include <algorithm>
#include <atomic>
#include <future>
#include <thread>
#include <unordered_set>

namespace town {



template<std::size_t jobsPerWorker=128,std::size_t chunk=16,class Work>
void planBatch(std::size_t count, Work work) {
    static_assert(jobsPerWorker>0 && chunk>0);
    std::atomic_size_t next = 0;
    const auto run = [&] {
        for (;;) {
            const auto begin = next.fetch_add(chunk, std::memory_order_relaxed);
            if (begin >= count) break;
            for (auto i = begin; i < std::min(count, begin + chunk); ++i) work(i);
        }
    };
    const auto workers = std::min<std::size_t>({4, std::thread::hardware_concurrency(), 1 + count/jobsPerWorker});
    std::vector<std::future<void>> tasks;
    for (std::size_t i = 1; i < workers; ++i) tasks.push_back(std::async(std::launch::async, run));
    run();
    for (auto& task : tasks) task.get();
}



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

}
