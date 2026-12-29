#pragma once

#include "views.hpp"
#include "plan.hpp"
#include "gen/vegetation.hpp"
#include <numbers>

namespace views {
inline View cottageIslandView(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    double best=-1e9;
    int checked=0;
    for (const auto& lake:land.ponds().all()) {
        if (lake.islet==0.) continue;
        const auto hut=lake.islandCentre();
        const auto cell=grid::cellAt(hut.x,hut.y);
        const auto origin=grid::cellOrigin(cell);
        const auto local=hut-origin;
        if (glm::any(glm::lessThan(local,glm::dvec2(60.))) ||
            glm::any(glm::greaterThan(local,glm::dvec2(grid::kCellSize-60.)))) continue;
        const auto buildings=gen::planCell(plan,cell);
        if (std::none_of(buildings.begin(),buildings.end(),[](const auto& b){return b.cottage;})) continue;
        const auto plants=gen::plantCell(plan,cell,1);
        std::vector<glm::dvec2> trees;
        for (const auto& group:plants.groups) if (gen::hasImpostor(group.model)) {
            for (auto k=group.first;k<group.first+group.count;++k) {
                const auto p=plants.data[k].pos;
                const auto q=origin+glm::dvec2(p.x,p.z);
                if (glm::distance(q,hut)<1.32*lake.islet) trees.push_back(q);
            }
        }
        for (int i=-4;i<=4;++i) {
            const double a=i*.19;
            const auto back=lake.axis*std::cos(a)+glm::dvec2(-lake.axis.y,lake.axis.x)*std::sin(a);
            const auto eye=hut-back*(1.71*lake.islet);
            if (lake.bank(eye)>-3.) continue;
            double score=.15*lake.islet+std::min(16.,double(trees.size()))-4.*std::abs(a);
            for (const auto t:trees) {
                if (glm::dot(t-hut,back)>0.) continue;
                score-=4.*std::max(0.,8.-town::segmentDistance(t,eye,hut));
            }
            if (score<=best) continue;
            v.pos={float(eye.x),float(lake.surface+lake.islet*.84-land.ground(eye)),float(eye.y)};
            v.target={float(hut.x),3.f,float(hut.y)};
            best=score;
        }
        if (++checked==16) break;
    }
    return v;
}

inline View lakeIslandView(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    if (std::string_view(v.name)=="lake-island") return cottageIslandView(v,plan);
    double best=-1e9;
    for (const auto& lake:land.ponds().all()) {
        if (lake.islet==0.) continue;
        const auto hut=lake.islandCentre();
        const auto across=glm::dvec2(-lake.axis.y,lake.axis.x);
        for (int i=0;i<12;++i) {
            const double a=i*(std::numbers::pi/6.);
            const auto back=lake.axis*std::cos(a)+across*std::sin(a);
            const auto eye=lake.centre-back*lake.half.x*2.18;
            const double altitude=lake.half.x*1.16;
            if (land.ground(eye)>lake.surface+altitude*.7) continue;
            // Keep the near bank low enough to see into the valley, then
            // prefer a distant, broken skyline with a saddle beside the peak.
            const auto acrossView=glm::dvec2(-back.y,back.x);
            const double rise=land.height(hut+back*1100.)-lake.surface;
            if (rise>480.) continue;
            double top=0., low=1e9;
            for (double offset:{-1460.,-730.,0.,730.,1460.}) {
                const auto p=hut+back*2750.+acrossView*offset;
                const double h=land.height(p)-lake.surface;
                top=std::max(top,h);
                low=std::min(low,h);
            }
            const double score=.42*std::min(top,1460.)+.47*std::min(top-low,1210.)
                              +.23*std::min(lake.surface,840.f)+.45*lake.half.x-.44*std::abs(rise-126.);
            if (score<=best) continue;
            const auto aim=lake.centre;
            v.pos={float(eye.x),float(lake.surface+altitude-land.ground(eye)),float(eye.y)};
            v.target={float(aim.x),float(lake.surface+altitude*.69-land.ground(aim)),float(aim.y)};
            best=score;
        }
    }
    return v;
}
}
