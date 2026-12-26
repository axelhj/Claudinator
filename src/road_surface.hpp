#pragma once
#include "plan.hpp"
#include "parking_sites.hpp"
namespace town {
inline bool pavedForDriving(const Plan& plan, glm::vec3 at) {
    const glm::dvec2 p(at.x, at.z);
    const auto cell = grid::cellAt(p.x, p.y);
    for (const auto& ref : plan.roadsNear(cell, 12).roads) {
        const auto& road = *ref.road;
        if (road.dirt) continue;
        for (std::size_t k = 1; k < road.pts.size(); ++k)
            if (segmentDistance(p, road.pts[k-1], road.pts[k]) <= road.width * .5 + .4) {
                const double y = !road.grade ? plan.island().ground(p) : road.gradeAt(arcLength(road, p));
                if (std::abs(y - at.y) < 3) return true;
            }
    }
    const auto lots = plan.plotsAt(cell);
    for (const auto& ref : lots.plots) {
        const auto& lot = *ref.plot;
        if (lot.parking == ParkingUse::None) continue;
        const auto delta = p - lot.centre, half = parkingHalf(lot);
        if (std::abs(glm::dot(delta, lot.right())) <= half.x &&
            std::abs(glm::dot(delta, lot.front)) <= half.y) return true;
    }
    return false;
}
}                   
