// Plans by seed, each built once per test process (ctest runs each test file in its own), so
// tests sharing a seed share its plan. Plans are read-only once built.
#pragma once

#include "plan.hpp"

#include <cstdint>
#include <map>
#include <memory>

inline const town::Plan& planOf(std::uint64_t seed) {
    static std::map<std::uint64_t, std::unique_ptr<const town::Plan>> plans;
    auto& p = plans[seed];
    if (!p) p = std::make_unique<const town::Plan>(seed);
    return *p;
}

inline const town::Plan& plan42() { return planOf(42); }
