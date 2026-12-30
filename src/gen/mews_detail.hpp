#pragma once

#include "gen/mews.hpp"
#include "gen/mews_paving.hpp"
#include "gen/parcel_alley.hpp"

namespace gen::mews {

inline void fittings(MeshBuilder& m,const Placement& a,const Placement& b,
                     const Path& route,bool desert,int lod) {
    const auto key=rng::hash(a.seed,b.seed,0x04EB);
    const auto d=route.last-route.first;
    const auto peak=std::max(a.base,b.base);
    const auto mount=[&](const Placement& p,float s) {
        const auto start=route.at(s);
        const auto at=start+route.across*wall(p,start,route.across);
        return glm::vec3(at.x,std::max(peak-.55f,p.base)+3.77f,at.y);
    };
    const glm::vec3 along(route.along.x,0.f,route.along.y);
    if (!lod) {
        const auto point=[&](float x,float t,float sag) {
            const auto v=glm::mix(mount(a,x),mount(b,x),t);
            return v-glm::vec3(0,4.f*t*(1.f-t)*sag,0);
        };
        parcel::alley::pendant(m,point,along,route.first+.79f*d,key|1u);
    }
    if (parcel::alley::shaded(a,desert) || (desert && key%3==0)) {
        const float s=route.first+.312f*d;
        const auto axis=[&](const Placement& p) {
            const auto u=right(p);
            return glm::vec3(u.x,0.f,u.y)*(glm::dot(u,route.along)>0 ? 1.f : -1.f);
        };
        // Each rail follows its own wall on a tapering lane.
        parcel::alley::canvas(m,mount(a,s),mount(b,s),axis(a),std::min(d*.448f,4.52f),key,lod,axis(b));
    }
}

inline void draw(MeshBuilder& m,const std::vector<Placement>& sites,const TerrainSurface* surface,
                 const fire::Cell* damage,bool desert,int lod) {
    if (lod>1) return;
    const auto broken=[&](const Placement& p) {
        const auto* burn=damage ? damage->find(p.seed) : nullptr;
        return burn && (burn->ruined() || !burn->breaches.empty());
    };
    each(sites,[&](const Placement& a,const Placement& b,const Path& route) {
        if (surface) paving(m.vertices(),*surface,route,a.seed,lod);
        if (!broken(a) && !broken(b)) fittings(m,a,b,route,desert,lod);
    });
}

} // namespace gen::mews
