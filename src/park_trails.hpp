#pragma once

#include "plan.hpp"
#include <numbers>

namespace gen {
inline double pathRadius(double a) {
    return .616 + .063 * std::sin(3. * a + .46) + .038 * std::cos(5. * a);
}

inline glm::dvec2 parkGate(const town::MetroPark& park, bool positive) {
    const double extent = park.promenade.empty() ? pathRadius(positive ? 0. : std::numbers::pi) : .74;
    return park.centre + park.along * ((positive ? extent : -extent) * park.radius.x);
}

inline bool onTrail(const town::MetroPark* park, glm::dvec2 p, double room) {
    if (!park) return false;
    const auto d = p - park->centre;
    const glm::dvec2 side(-park->along.y, park->along.x);
    const auto q = glm::dvec2(glm::dot(d, park->along), glm::dot(d, side)) / park->radius;
    if (glm::length(d) < 14. + room ||
        (std::abs(q.x) <= .86 && std::abs(q.y) * park->radius.y < room + .8) ||
        (std::abs(q.y) <= .82 && std::abs(q.x) * park->radius.x < room + .8)) return true;
    const auto& path = park->promenade;
    if (!path.empty()) for (const auto end : {path.front(), path.back()}) {
        const auto entry = parkGate(*park, glm::dot(end - park->centre, park->along) > 0.);
        if (town::segmentDistance(p, entry, end) < room + .4) return true;
    }
    for (std::size_t k = 1; k < path.size(); ++k)
        if (town::segmentDistance(p, path[k - 1], path[k]) < room + 1.) return true;
    return std::abs(glm::length(q) - pathRadius(std::atan2(q.y, q.x))) * park->radius.y < room;
}

} // namespace gen
