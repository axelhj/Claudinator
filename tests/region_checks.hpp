#pragma once
#include "plan.hpp"
#include <doctest.h>
#include <algorithm>

inline void checkCityHighways(const town::Plan& plan) {
    for (const auto& [key, tile] : plan.metro().districts()) {
        const auto corner = glm::dvec2(tile.cell) * town::kLayoutSize;
        for (int i = 0; i <= 4; ++i) {
            const auto p = corner + glm::dvec2(0, i * town::kLayoutSize / 4);
            CHECK(std::abs(plan.metro().builtCoverage(p - glm::dvec2(.001, 0)) -
                           plan.metro().builtCoverage(p + glm::dvec2(.001, 0))) < .01f);
        }
    }
    for (const auto& city : plan.metro().metros()) {
        double nearest = 1e18;
        for (const auto& road : plan.roads().roads) {
            if (road.kind != town::RoadKind::Highway) continue;
            for (std::size_t k = 1; k < road.pts.size(); ++k)
                nearest = std::min(nearest, town::segmentDistance(city.centre, road.pts[k - 1], road.pts[k]));
        }
        CAPTURE(city.centre.x);
        CAPTURE(city.centre.y);
        CAPTURE(nearest);
        CHECK(nearest < 300.0);
        CHECK(plan.island().shore(city.centre) > 0.0);
    }
}
