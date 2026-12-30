#pragma once

#include "plots.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>

namespace town {

// The centre of a small market town can support a row of shops. Isolated
// residential clusters and country lanes do not acquire an urban fringe.
inline bool hasUrbanFrontage(const Neighbourhood& h) {
    return !h.village && !h.archipelago && !h.suburb && h.zone != grid::Zone::Industrial &&
           (h.zone == grid::Zone::Downtown || h.centreReach > 0. || h.dense || h.avenue || h.oldTown);
}

inline bool inUrbanCore(const Neighbourhood& h, glm::dvec2 at) {
    if (!hasUrbanFrontage(h)) return false;
    const double radius = h.zone == grid::Zone::Downtown || h.dense || h.oldTown || h.avenue
        ? h.reach : std::min(h.reach, h.centreReach + kCentreFringe);
    return glm::distance(at, h.centre) <= radius;
}

// Keep cornice lines related along a street, with occasional taller corner
// houses. Small town streets stop at four storeys. Large cities also have
// entire low streets and, in some districts, rows rising to nine storeys.
inline int streetStoreys(const Neighbourhood& h, std::uint64_t street, std::uint64_t building, bool corner) {
    if (h.zone != grid::Zone::Downtown && !h.dense) return 4;
    const int height = 4 + int(street % 5);
    const int step = corner ? (building % 3 == 0 ? 1 : 0) : (building % 6 == 0 ? -1 : 0);
    return std::clamp(height + step, 4, 9);
}

// Retry the gaps left by deep, freestanding lots with narrow, shallow plots.
// This runs after the main parcels and special sites. It neither displaces
// them nor changes their random streams. The regular site and road clearance
// checks still apply to every additional address.
template<class Builder>
void infillStreets(Builder& b) {
    if (!b.island.planetary()) return;
    for (const Road& road : b.net.roads) {
        if (road.hood < 0 || road.sidewalk < 1. || road.dirt || road.slip ||
            road.highwayRoute() || road.crosstown || road.layer != 0) continue;
        const auto& h = b.hoods[road.hood];
        if (!hasUrbanFrontage(h) || h.oldTown) continue;
        const auto district = rng::hash(b.island.seed(), 0xD37A, int(h.centre.x), int(h.centre.y));
        for (std::size_t k=1; k<road.pts.size(); ++k) {
            const auto start = road.pts[k-1], delta = road.pts[k] - start;
            const double length = glm::length(delta);
            if (length < 11.) continue;
            const auto tangent = delta / length;
            const auto street = rng::hash(district, int(start.x*4.), int(start.y*4.),
                                          int(road.pts[k].x*4.), int(road.pts[k].y*4.));
            // Leave a mixture of open and built streets, especially along
            // the edge of a centre. Both sides share the height profile.
            if (street % 11 == 0) continue;
            for (double side : {-1.,1.}) {
                const auto front = side * glm::dvec2(tangent.y,-tangent.x);
                Rng r(rng::hash(street,side > 0.));
                bool continuing = false;
                for (double x = .8; x + 9.5 <= length - .8;) {
                    const double width = std::min(length - .8 - x, double(r.uniform(10.2f,15.9f)));
                    const auto mid = start + (x + width*.5)*tangent;
                    Plot p;
                    p.front = front;
                    p.hood = road.hood;
                    p.zone = grid::Zone::Downtown;
                    p.verge = 1.25f;
                    p.seed = rng::hash(street,0xF14E,int(mid.x*4.),int(mid.y*4.),side>0.);
                    p.rowFloors = std::uint8_t(streetStoreys(h,street,p.seed,!continuing || x+width+10.>length));
                    bool placed = false;
                    for (double depth : {double(r.uniform(14.f,19.f)), 10.6}) {
                        p.size = {width, depth};
                        p.centre = mid - front * (road.halfCorridor() + p.verge + .5*depth);
                        if (!inUrbanCore(h,p.centre) || !b.fits(p)) continue;
                        b.add(p);
                        x += width;
                        placed = continuing = true;
                        break;
                    }
                    // Dropping the whole width here would miss corner sites
                    // just beyond the intersecting street's pavement.
                    if (!placed) {
                        x += 3.2;
                        continuing = false;
                    }
                }
            }
        }
    }
}

}
