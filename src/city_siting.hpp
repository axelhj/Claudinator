#pragma once

#include "province_survey.hpp"
#include <algorithm>
#include <span>

namespace town::province {

// Evaluate the through corridors before assigning the provincial capital.
// The full network subsequently bends around the built-up footprint.
inline double trunkProximity(std::span<const Outlet> links,Point at) {
    double best=1.e12;
    for (const auto& a:links) for (const auto& b:links) {
        if (!a.highway || &a==&b) continue;
        const Point d=b.at-a.at;
        if (glm::dot(d,d)<1.) continue;
        const double t=glm::clamp(glm::dot(at-a.at,d)/glm::dot(d,d),0.,1.);
        const auto distance=glm::distance(at,a.at+t*d);
        best=std::min(best,distance+(b.highway ? 0. : 21000.));
    }
    return 1.-glm::smoothstep(6000.,98000.,best);
}

inline void rankCapital(const terrain::Island& land,auto& sites,const Sketch& area) {
    // A minority seek high ground or a coast even where a valley
    // alignment would be cheaper. Final slope and water checks still apply.
    const bool hillside=area.id%13==0;
    const bool seaside=area.id%4==0;
    for (auto& site:sites) {
        const double h=land.ground(site.at);
        if (hillside) site.score+=1.3*glm::smoothstep(95.,360.,h)*(1.-glm::smoothstep(630.,1150.,h));
        if (seaside) site.score+=1.1*(1.-glm::smoothstep(1300.,6800.,site.shore));
        site.score+=.69*trunkProximity(area.outlets,site.at);
    }
    std::sort(sites.begin(),sites.end(),[](auto a,auto b){return a.score!=b.score?a.score>b.score:a.id<b.id;});
}

}
