#pragma once

#include "shared_plan.hpp"

// Only use this in cases that exercise a local feature independently of
// the number, order and position of distant sites. Regional tests always
// use their own frame or the original plan42().
bool compactFeatureRun();

inline const town::Plan& featurePlan42() {
    if (!compactFeatureRun()) return plan42();
    static const auto& local=[]() -> const town::Plan& {
        auto frame=town::catalogue(42).front();
        frame.bounds=grid::Bounds{};
        if (std::getenv("TOWN_TEST_METRICS"))
            std::cerr << "Local reference world, half extent " << frame.bounds.half().x << " m\n";
        return planOf(frame);
    }();
    return local;
}
