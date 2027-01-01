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

// Tiled walks and their stone landings share a park-local slab grid.
// World floats lose the joints in remote provinces. Centre the middle
// slab on the axis and keep u clear of the shader's 16 cm kerb strip.
inline glm::vec2 parkPaving(const town::MetroPark& park,glm::dvec2 d) {
    const double base=1.5*std::ceil((park.radius.y+16.)/1.5)+.75+.16;
    const glm::dvec2 side(-park.along.y,park.along.x);
    return {base+glm::dot(d,side),glm::dot(d,park.along)};
}

inline std::pair<glm::dvec2,glm::dvec2> parkCrossWalk(const town::MetroPark& park) {
    const glm::dvec2 side(-park.along.y,park.along.x);
    const auto offset=side*park.radius.y;
    auto south=park.centre-offset*pathRadius(-std::numbers::pi*.5);
    const auto& path=park.promenade;
    if (!path.empty()) {
        const auto distance=[&](auto p) { return std::abs(glm::dot(p-park.centre,park.along)); };
        south=*std::min_element(path.begin(),path.end(),[&](auto a,auto b){return distance(a)<distance(b);});
    }
    return {south,park.centre+offset*pathRadius(std::numbers::pi*.5)};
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
