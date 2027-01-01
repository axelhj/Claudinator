#pragma once

#include "province_survey.hpp"
#include "rng.hpp"
#include <cmath>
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


// Give a coastal market a chance to move right down to the sand, whatever
// its population. Do this before the road, rail and airport surveys so
// that the chart and the street-level plan share the same destination.
inline void beachMarkets(const terrain::Island& land,Sketch& area) {
    for (auto& site:area.settlements) {
        if (site.population<3000 || rng::hash(site.id,0xC178)%10>=5) continue;
        const double shore=land.shore(site.centre);
        if (shore<1050. || shore>24500.) continue;
        // Look along several rays. A point on a cliff or a spit is not a
        // suitable centre even if its distance field looks attractive.
        const auto find=[&]() -> std::optional<Point> {
            for (int i=0;i<16;++i) {
                const Point ray(std::cos(i*2.39996323),std::sin(i*2.39996323));
                auto low=site.centre,high=low+ray*22100.;
                if (land.shore(high)>0.) continue;
                for (int j=0;j<15;++j) {
                    const auto mid=.5*(low+high);
                    (land.shore(mid)>0. ? low : high)=mid;
                }
                const auto slope=[&](Point d){return land.shore(low+d)-land.shore(low-d);};
                const Point gradient(slope({24.,0.}),slope({0.,24.}));
                if (glm::length(gradient)<1.) continue;
                const Point in=glm::normalize(gradient),along(-in.y,in.x);
                const auto p=low+in*(site.population>=60000 ? 490. : 375.);
                const auto offset=glm::abs(p-centre(area.key));
                if (std::max(offset.x,offset.y)>span*.5-17200. || land.shore(p)<260. ||
                    land.reservesWater(p,135.) || wilderness(land,p)) continue;
                if (std::any_of(area.settlements.begin(),area.settlements.end(),[&](const auto& other) {
                    return site.id!=other.id && glm::distance(other.centre,p)<std::max(site.bypass.radius+2650.,5800.);
                })) continue;
                bool dry=true;
                for (double d:{-105.,0.,105.}) {
                    const auto edge=low+along*d+in*59.;
                    const double h=land.ground(edge);
                    if (h<=.03 || h>3.6 || land.ground(edge-in*20.)>=2.1 ||
                        land.reservesWater(edge+in*16.,27.)) dry=false;
                }
                if (!dry) continue;
                const auto h=land.ground(p);
                if (h<3.) continue;
                for (int x=-1;x<=1;++x) for (int y=-1;y<=1;++y) {
                    const auto q=p+Point(x,y)*180.;
                    const double edge=land.ground(q);
                    if (edge<2. || std::abs(edge-h)>20. || land.reservesWater(q,24.)) dry=false;
                }
                if (dry) return p;
            }
            return {};
        };
        if (auto at=find()) site.centre=site.anchor=*at;
    }
}

}
