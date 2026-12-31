#pragma once

#include "airfields.hpp"

#include <algorithm>

namespace town {

// The two pad axes and the road normal are the separating axes of a
// segment and a rectangle. Test each pad separately to keep the spaces
// between a hub's runways available for roads and its gate approach.
inline bool crossesAirfield(const Airfield& field, glm::dvec2 from, glm::dvec2 to, double margin) {
    const auto a = field.local(from), b = field.local(to);
    const auto lo = glm::min(a, b), hi = glm::max(a, b);
    const auto overlaps = [&](double left, double right, double front, double back) {
        if (hi.x < left-margin || lo.x > right+margin || hi.y < front-margin || lo.y > back+margin)
            return false;
        const glm::dvec2 normal(a.y-b.y, b.x-a.x);
        const glm::dvec2 centre((left+right)*.5, (front+back)*.5);
        const glm::dvec2 half((right-left)*.5+margin, (back-front)*.5+margin);
        return std::abs(glm::dot(normal, a-centre)) <= glm::dot(glm::abs(normal), half);
    };
    const double end = field.length*.5 + kPadEnd;
    return overlaps(-end, end, field.padFront(), field.apronTo()+kPadBack) ||
           (field.widebodyAirport() && overlaps(hub::left, hub::right, -hub::halfLength-kPadEnd,
                                              hub::halfLength+kPadEnd));
}

inline bool crossesAirfield(const Airfield& field, const std::vector<glm::dvec2>& path, double margin) {
    for (std::size_t k = 1; k < path.size(); ++k)
        if (crossesAirfield(field, path[k-1], path[k], margin)) return true;
    return false;
}

// A smoothed approach may graze the apron-side corner of the pad.
// Keep the original grades outside a short bend. The caller still checks
// every resulting chord for terrain, water and all airport clearances.
inline void skirtApronCorner(const Airfield& field, std::vector<glm::dvec2>& path) {
    for (std::size_t k = 1; k < path.size(); ++k) {
        const auto p = path[k-1], q = path[k];
        const double length = glm::distance(p, q);
        if (length < 1. || !crossesAirfield(field, p, q, 16.)) continue;
        for (const double sign : {-1., 1.}) {
            const auto corner = field.at(sign * (field.length*.5 + kPadEnd + 32.), field.apronTo() + kPadBack + 32.);
            if (glm::distance(p, corner) + glm::distance(corner, q) > length + 32. ||
                crossesAirfield(field, p, corner, 16.) || crossesAirfield(field, corner, q, 16.)) continue;
            const auto d = (q-p) / length;
            const double t = glm::dot(corner-p, d);
            std::vector<glm::dvec2> turn;
            if (t > 251.) turn.push_back(p + d*(t-250.));
            turn.push_back(corner);
            if (t+251. < length) turn.push_back(p + d*(t+250.));
            path.insert(path.begin() + std::ptrdiff_t(k), turn.begin(), turn.end());
            k += turn.size();
            break;
        }
    }
}

}
