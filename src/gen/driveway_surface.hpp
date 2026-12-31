#pragma once

#include "gen/placement.hpp"
#include "roads.hpp"

namespace gen {

inline double walkLift(int lod) { return lod == 0 ? .032 : .095; }
inline float driveSlab(const Placement& p) { return p.garage ? p.base+.025f : 0.f; }

inline double walkHeight(const FrontWalk& w, const terrain::Island& land, glm::dvec2 world,
                         float along, double ground, float slab, int lod) {
    double h = ground + walkLift(lod);
    const float gap = w.gate.y+w.verge-along;
    const bool garage=slab>0.f && w.truck && w.verge>0.f;
    double kerb=0.;
    if (w.verge != 0 && (gap<1.6f || garage)) {
        const auto end = world + glm::dvec2(w.front*gap);
        kerb=town::roadHeight(land,end)+.162+(lod ? .25 : 0.);
        if (gap<1.6f) h=glm::mix(kerb,h,glm::clamp(double(gap)/1.6,0.,1.));
    }
    if (slab > 0) {
        const double t = glm::clamp(double(along-w.start.y)/(w.gate.y-w.start.y),0.,1.);
        h = glm::mix(double(slab),h,t);
    }
    // A long garage setback on a steep hill may meet a sidewalk a
    // metre above the raw ground. Carry that rise over the whole apron
    // so the last axle does not hit a short, nearly vertical ramp.
    if (garage) {
        const double span=w.gate.y+w.verge-w.start.y;
        const double weight=glm::smoothstep(.035,.12,(kerb-slab)/span);
        h=glm::mix(h,glm::mix(kerb,double(slab),glm::clamp(gap/span,0.,1.)),weight);
    }
    return h;
}

}
