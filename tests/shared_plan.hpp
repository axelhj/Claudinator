#pragma once

#include "plan.hpp"

#include <cstdint>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <tuple>
#include <map>
#include <memory>
#include <mutex>

inline auto testPlanKey(const town::RegionFrame& frame) {
    return std::tuple{frame.worldSeed,frame.id,frame.terrainSeed,frame.origin.x,frame.origin.y,
                      frame.bounds.halfCells.x,frame.bounds.halfCells.y,frame.population,
                      frame.planetary,frame.streaming,frame.province.x,frame.province.y,frame.neighbours};
}

inline const town::Plan& planOf(const town::RegionFrame& frame) {
    using Key = decltype(testPlanKey(frame));
    static std::map<Key, std::unique_ptr<const town::Plan>> plans;
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    const auto key=testPlanKey(frame);
    auto& p = plans[key];
    if (!p) {
        const auto start = std::chrono::steady_clock::now();
        p = std::make_unique<const town::Plan>(frame);
        if (std::getenv("TOWN_TEST_METRICS"))
            std::cerr << "plan seed=" << frame.worldSeed << " region=" << frame.id << " seconds="
                      << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << std::endl;
    }
    return *p;
}
inline const town::Plan& planOf(std::uint64_t seed) { return planOf(town::catalogue(seed).front()); }
inline const town::Plan& plan42() { return planOf(42); }
