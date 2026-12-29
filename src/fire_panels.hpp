#pragma once

#include "fire.hpp"

namespace fire {

// Select the nearest intact wall section on the actual setback perimeter.
// Use equal bays per face, including on concrete walls without any glazing.
inline std::optional<Breach> nextPanel(const Building& b,const Structure& damage,bool thermal) {
    const auto& v=b.view;
    if (b.levels.empty()) return {};
    const auto& box=b.levels.front().bounds;
    float occupied=0.f,perimeter=0.f;
    float best=thermal ? 1.e6f : 8.f;
    std::optional<Breach> next;
    for (const auto& [f,w]:footprintWalls(box.min,box.max,(v.bottom+v.top)*.5f)) {
        const int count=std::max(1,int(std::round(w/3.6f)));
        const float width=w/count;
        perimeter+=w;
        for (int i=0;i<count;++i) {
            const auto centre=f.at((i+.5f)*width,0);
            const auto gone=[&](glm::vec3 at) {
                return std::any_of(damage.breaches.begin(),damage.breaches.end(),
                    [&](const Breach& hole){return hole.covers(at);});
            };
            // Sample the width as well as the centre. Two hits may share a bay.
            for (float portion:{-.4f,-.2f,0.f,.2f,.4f})
                if (gone(centre+f.right*(portion*width))) occupied+=width*.2f;
            if (gone(centre)) continue;
            const float distance=glm::distance(centre,v.hit);
            if (distance>=best) continue;
            best=distance;
            next=Breach{centre,v.bottom,v.top,width*.51f};
        }
    }
    if (thermal && occupied>=perimeter*.48f) return {};
    return next;
}

} // namespace fire
