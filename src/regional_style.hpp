#pragma once

#include "plan.hpp"
#include "daylight.hpp"
#include "rng.hpp"

namespace town {



inline float mediterraneanSun(const Plan& plan,glm::dvec2 at) {
    if (!plan.frame().home()) return 0.f;
    const auto& land=plan.island();
    const double offshore=glm::dot(at-land.mainCentre(),land.beachDir());
    return float(glm::smoothstep(165000.,365000.,offshore));
}

// Air clears on roughly one front in three. Ease between the two
// adjoining air masses so a long flight never crosses a colour step.
inline float clearAir(std::uint64_t seed,double seconds) {
    const double phase=seconds/350.;
    const auto front=std::int64_t(std::floor(phase));
    const auto clear=[&](auto i){return rng::hash(seed,0xA1F,i)%100<34 ? 1.f : 0.f;};
    return glm::mix(clear(front),clear(front+1),glm::smoothstep(.16f,.84f,float(phase-front)));
}

inline float urbanHaze(const Plan& plan,glm::dvec3 eye) {
    const glm::dvec2 p(eye.x,eye.z);
    double haze=0.;
    for (const auto& m:plan.metro().metros())
        haze=std::max(haze,1.-glm::smoothstep(.65*m.radius,m.radius+11500.,glm::distance(p,m.centre)));
    for (const auto& town:plan.towns()) {
        const double radius=town.city ? 8900. : 2950.;
        const auto delta=p-town.centre;
        if (glm::dot(delta,delta)<radius*radius)
            haze=std::max(haze,(town.city ? 1. : .51)*(1.-glm::smoothstep(radius*.2,radius,glm::length(delta))));
    }
    return float(haze*(1.-glm::smoothstep(800.,4200.,eye.y)));
}

inline dayclock::Light regionalLight(const Plan& plan,glm::dvec3 eye,double t) {
    auto light=dayclock::at(t);
    light.clearSun=mediterraneanSun(plan,{eye.x,eye.z})*(1.f-light.night);
    // The same airborne haze scatters city lights at night and mutes
    // the blue horizon by day. Night lighting keeps the urban mask alone.
    if (light.night>0.f) light.skyglow=urbanHaze(plan,eye);
    else {
        const float clear=clearAir(plan.seed(),t);
        light.skyglow=clear>0.f ? glm::mix(1.f,urbanHaze(plan,eye),clear) : 1.f;
    }
    return light;
}



inline void iberianQuarter(Neighbourhood& h,const Metro& city,glm::ivec2 cell,int x,int z,std::uint64_t salt) {
    if (h.zone!=grid::Zone::Downtown) return;
    if (salt&1u) std::swap(x,z);
    if (salt&2u) x=3-x;
    if (salt&4u) z=3-z;
    const bool core=layoutAt(city.centre)==cell;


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

}
