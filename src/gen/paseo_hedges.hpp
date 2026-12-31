#pragma once

#include "gen/fence.hpp"
#include "gen/square.hpp"

namespace gen::paseo {
inline constexpr glm::vec3 half(2.11f,.36f,.36f),tint(.32f,.46f,.19f);

// Keep the existing masonry planter collidable. The clipped foliage
// above it uses the same yielding panel as the hedges along streets.
template<class Add>
void boxes(const terrain::Island& land,const town::Plot& p,Add add) {
    if (p.site!=town::PublicSite::Paseo) return;
    const float span=float(p.size.x*.5);
    for (float sign:{-1.f,1.f}) for (float x=-span+9;x<span-4;x+=18) {
        if (std::abs(x)<6.f) continue;
        const float z=sign*4.64f;
        const float y=float(land.ground(onPlot(p,{x,z})))+.16f;
        add(x,y,z);
    }
}

inline FencePanel panel(const town::Plot& p,glm::dvec2 origin,float x,float y,float z) {
    const auto end=[&](float dx) {
        const auto v=onPlot(p,{x+dx,z})-origin;
        return glm::vec3(v.x,y+.72f-half.y,v.y);
    };
    return {end(-half.x),end(half.x),2*half.y,2*half.z,true,0,tint,FenceStyle::Hedge};
}
inline void panels(const terrain::Island& land,const town::Plot& p,glm::dvec2 origin,
                   std::vector<FencePanel>& out) {
    boxes(land,p,[&](float x,float y,float z) { out.push_back(panel(p,origin,x,y,z)); });
}
}
