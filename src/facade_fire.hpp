#pragma once

#include "facade_light.hpp"
#include "fire_panels.hpp"

namespace fire {
// One record per active ignition, independent of pane count. Keep fresh
// apertures ahead of old fires when bombardment saturates the draw list.
inline void facadeLights(std::vector<FacadeLight>& out,const Scene& scene,glm::dvec3 eye) {
    out.clear();
    const auto& active=scene.active();
    for (bool opening:{true,false}) {
        for (auto it=active.rbegin();it!=active.rend();++it) {
            if (out.size()>=FacadeBlock::limit) return;
            const auto& b=*it;
            const auto& v=b.view;
            const float age=float(scene.seconds()-b.start);
            if (age<-kExteriorBurn || v.ruined() || b.levels.empty() || glm::distance(b.origin,eye)>3500.) continue;
            if (opening && (v.breaches.empty() || age>3.f-kExteriorBurn)) continue;
            if (!opening && (!v.burning() || (v.radius<=0.f && age>=0.f))) continue;
            const auto emit=[&](glm::vec3 hit,float bottom,float top,float radius) {
                for (const auto& level:b.levels) {
                    const float lo=std::max(bottom,level.base), hi=std::min(top,level.top);
                    if (hi<=lo || out.size()>=FacadeBlock::limit) continue;
                    const auto c=level.bounds.centre();
                    const auto half=level.bounds.size()*.5f;
                    out.push_back({b.world(hit),b.front,half,{hit.x-c.x,hit.z-c.y},
                        float(b.origin.y)+lo,float(b.origin.y)+hi,radius,age});
                }
            };
            if (opening) {
                for (const auto& cut:v.breaches) if (cut.radius>0.f)
                    emit(cut.hit,cut.bottom,cut.top,-cut.radius);
            } else {
                // Local smoke marks the struck bay before the room ignites.
                emit(v.hit,v.bottom,v.top,age<0.f ? 3.2f : v.radius);
            }
        }
    }
}
}
