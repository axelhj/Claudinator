#pragma once

#include "fire.hpp"
#include "gen/parcel_geometry.hpp"
#include <span>

namespace fire {

void panelDebris(const Building&,fx::Particles&,std::span<const Breach>);

inline constexpr double kExteriorBurn=15., kVentAge=60.;
inline bool panelFloor(const Structure& s) { return s.steel && !s.industrial && s.floors>1; }

// Select bays along the actual setback perimeter, including concrete walls.
// A direct hit opens the next nearby bay. Heat vents only the glazing in a single
// group, counting the width already missing from earlier impacts.
inline std::vector<Breach> panels(const Building& b,const Structure& damage,bool thermal) {
    const auto& v=b.view;
    if (b.levels.empty()) return {};
    const auto& box=b.levels.front().bounds;
    struct Bay { Breach hole; float distance,intact; };
    std::vector<Bay> bays;
    float occupied=0.f,perimeter=0.f;
    const auto gone=[&](glm::vec3 at) {
        return std::any_of(damage.breaches.begin(),damage.breaches.end(),
            [&](const Breach& hole){return (thermal || !hole.glassOnly) && hole.covers(at);});
    };
    for (const auto& [f,w]:gen::parcel::walls(box,b.outline,(v.bottom+v.top)*.5f)) {
        const int count=std::max(1,int(std::round(w/3.6f)));
        const float width=w/count;
        perimeter+=w;
        for (int i=0;i<count;++i) {
            const auto centre=f.at((i+.5f)*width,0);
            const float distance=glm::distance(centre,v.hit);
            if (!thermal && distance>=8.f) continue;
            const bool missing=gone(centre);
            float used=missing ? width*.2f : 0.f;
            if (thermal) {
                for (float portion:{-.4f,-.2f,.2f,.4f})
                    if (gone(centre+f.right*(portion*width))) used+=width*.2f;
                occupied+=used;
            }
            if (!missing) bays.push_back({{centre,v.bottom,v.top,width*.51f},distance,width-used});
        }
    }
    std::stable_sort(bays.begin(),bays.end(),[](auto& a,auto& b){return a.distance<b.distance;});
    std::vector<Breach> selected;
    for (const auto& bay:bays) {
        if (thermal && occupied>=perimeter*.48f) break;
        selected.push_back(bay.hole);
        selected.back().glassOnly=thermal;
        if (!thermal) break;
        occupied+=bay.intact;
    }
    return selected;
}

} // namespace fire
