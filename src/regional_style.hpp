#pragma once

#include "plan.hpp"
#include "daylight.hpp"
#include "rng.hpp"

namespace town {

// The two continental masses are on opposite sides of the home coast.
// Blend the sky over open sea. City identity is fixed at the metro centre.
inline float mediterraneanSun(const Plan& plan,glm::dvec2 at) {
    if (!plan.frame().home()) return 0.f;
    const auto& land=plan.island();
    const double offshore=glm::dot(at-land.mainCentre(),land.beachDir());
    return float(glm::smoothstep(165000.,365000.,offshore));
}

inline dayclock::Light regionalLight(const Plan& plan,glm::dvec3 eye,double t) {
    auto light=dayclock::at(t);
    light.clearSun=mediterraneanSun(plan,{eye.x,eye.z})*(1.f-light.night);
    return light;
}

// Group adjacent neighbourhoods rather than drawing a new style per plot.
// Keep the big venues in the city centre, a single pair per metro.
inline void iberianQuarter(Neighbourhood& h,const Metro& city,glm::ivec2 cell,int x,int z,std::uint64_t salt) {
    if (h.zone!=grid::Zone::Downtown) return;
    if (salt&1u) std::swap(x,z);
    if (salt&2u) x=3-x;
    if (salt&4u) z=3-z;
    const bool core=layoutAt(city.centre)==cell;
    // A satellite centre has a business district around its own transit
    // corridor. Keep the low historic blocks and the stadium at the main hub.
    if (!core && std::any_of(city.centres.begin(),city.centres.end(),[&](auto p) { return layoutAt(p)==cell; })) {
        const int boulevard=city.population>=1000000 ? 1 : 2;
        h.avenue=x==0 || z==3 || (boulevard==2 && x==3);
        if (x==0 && z==1) h.site=PublicSite::Paseo;
        else if (z==3 && x==boulevard) h.site=PublicSite::Garden;
        else if (z==0 && x==0) h.site=PublicSite::Plaza;
        return;
    }
    const bool historic=core || (rng::hash(salt,0xF09)%5==0);
    h.oldTown=historic && x<2 && z<2;
    h.avenue=!h.oldTown && (x<3 || z==1);
    if (h.oldTown) h.site=(x==z ? PublicSite::Plaza : PublicSite::None);
    if (!h.avenue) return;
    if (core && x==2 && z==1) h.site=PublicSite::Arena;
    else if (core && x==1 && z==2) h.site=PublicSite::Mall;
    else if (z==3 && x==1) h.site=PublicSite::Garden;
    else if (x==2 && z==2) h.site=PublicSite::Paseo;
    else if ((x+2*z+salt)%7==0) h.site=PublicSite::Plaza;
}

} // namespace town
