#pragma once

#include "gen/placement.hpp"
#include "roads.hpp"

namespace gen {

inline double walkLift(int lod) { return lod == 0 ? .032 : .095; }
inline float driveSlab(const Placement& p) { return p.garage ? p.base+.025f : 0.f; }

// Shared by the visible paving, the garage collision mesh and the four tyre contacts.
inline double walkHeight(const FrontWalk& w, const terrain::Island& land, glm::dvec2 world,
                         float along, double ground, float slab, int lod) {
    double h = ground + walkLift(lod);
    const float gap = w.gate.y+w.verge-along;
    if (w.verge != 0 && gap < 1.6f) {
        const auto end = world + glm::dvec2(w.front*gap);
        const double kerb = town::roadHeight(land,end)+.15+(lod ? .25 : 0.);
        h = glm::mix(kerb+.012,h,glm::clamp(double(gap)/1.6,0.,1.));
    }
    if (slab > 0) {
        const double t = glm::clamp(double(along-w.start.y)/(w.gate.y-w.start.y),0.,1.);
        h = glm::mix(double(slab),h,t);
    }
    return h;
}

} // namespace gen
