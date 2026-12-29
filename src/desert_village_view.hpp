#pragma once
#include "views.hpp"

namespace views {

// Survey actual roadside plots so these views exercise the same architecture,
// orientation and doorway that are generated when walking through a village.
inline View desertVillageView(View v,const town::Plan& plan) {
    if (!plan.frame().desert()) return v;
    const bool fort=std::string_view(v.name)=="desert-fort";
    const bool door=std::string_view(v.name)=="desert-door";
    auto best=v;
    double score=-1.e9;
    const auto at=[&](glm::dvec2 p,double y) {
        return glm::vec3(p.x,y-plan.island().ground(p),p.y);
    };
    for (bool small:{true,false}) {
        int count=0;
        for (const auto& hood:plan.hoods()) {
            if (hood.village!=small || (!small && hood.zone!=grid::Zone::Residential)) continue;
            if (++count>30) break;
            const auto cell=grid::cellAt(hood.centre.x,hood.centre.y);
            const auto origin=grid::cellOrigin(cell);
            const auto buildings=gen::planCell(plan,cell);
            const int homes=int(std::count_if(buildings.begin(),buildings.end(),[](const auto& p){return p.desert;}));
            for (const auto& p:buildings) {
                if (!p.desert) continue;
                const auto house=p.model().villa;
                if ((fort && !house.fortified()) || (door && house.fortified())) continue;
                const glm::dvec2 front=p.forward,right(front.y,-front.x);
                const auto centre=origin+glm::dvec2(p.centre);
                const double width=p.footprint.size().x;
                const double light=glm::dot(front,glm::dvec2(.82,.56));
                const double rank=std::min(homes,24)+light*14.+(fort ? -std::abs(width-22.) :
                                  door ? (house.facade.a.arch ? 5. : 0.) : house.fortified() ? 9. : 0.);
                if (rank<=score) continue;
                const auto facade=centre+front*double(p.footprint.max.y);
                if (fort) {
                    const auto from=facade+front*(width*.64+2.2)+right*(width*.23);
                    bool clear=true;
                    for (const auto& obstacle:buildings) {
                        if (p.seed==obstacle.seed) continue;
                        const glm::dvec2 n=obstacle.forward;
                        const auto d=from-origin-glm::dvec2(obstacle.centre);
                        const glm::vec2 local(glm::dot(d,glm::dvec2(n.y,-n.x)),glm::dot(d,n));
                        const auto& f=obstacle.footprint;
                        if (glm::distance(local,glm::clamp(local,f.min,f.max))<1.6f) clear=false;
                    }
                    if (!clear) continue;
                    best={v.name,at(from,p.base+6.6),at(facade-front*2.,p.base+4.93),58.f};
                } else if (door) {
                    best={v.name,at(facade+front*8.+right*2.7,p.base+1.86),at(facade,p.base+3.),53.f};
                } else {
                    best={v.name,at(facade+front*51.+right*42.,p.base+36.),
                          at(facade-front*15.,p.base+3.),55.f};
                }
                score=rank;
            }
        }
        if (score>-1.e9) break;
    }
    return best;
}
}
