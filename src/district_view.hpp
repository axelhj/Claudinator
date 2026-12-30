#pragma once

#include "plan.hpp"
#include "views.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

namespace views {

namespace districts {

inline View camera(View v,const town::Plan& plan,glm::dvec2 eye,double level,glm::dvec2 at,double target,float fov) {
    const auto point=[&](glm::dvec2 p,double y) {
        return glm::vec3(p.x,y-plan.island().ground(p),p.y);
    };
    v.pos=point(eye,level);
    v.target=point(at,target);
    v.fov=fov;
    return v;
}

inline View lakeside(View view,const town::Plan& plan) {
    double best=0.;
    for (const auto& lake:plan.island().ponds().all()) {
        if (!lake.urban || lake.half.x<180.) continue;
        const auto tile=plan.layout(town::layoutAt(lake.centre));
        if (!tile) continue;
        std::array<double,12> score{};
        for (const auto& plot:tile->plots) {
            const auto v=plot.centre-lake.centre;
            const double d=glm::length(v);
            if (d<1. || d>lake.reach()+300.) continue;
            const auto i=grid::floorMod(int(std::round(std::atan2(v.y,v.x)*6./std::numbers::pi)),12);
            const double weight=1.-.6*glm::smoothstep(lake.reach(),lake.reach()+240.,d);
            score[i]+=weight;
            score[(i+11)%12]+=.6*weight;
            score[(i+1)%12]+=.6*weight;
        }
        for (int i=0;i<12;++i) {
            if (score[i]<=best) continue;
            best=score[i];
            const auto direction=glm::dvec2(std::cos(i*std::numbers::pi/6.),std::sin(i*std::numbers::pi/6.));
            const auto from=lake.centre-direction*(.72*lake.half.y);
            const auto at=lake.centre+direction*(lake.reach()*.86);
            view=camera(view,plan,from,lake.surface+65.,at,lake.surface+11.,55.f);
        }
        if (best>=120.) break;
    }
    return view;
}

inline View hillside(View view,const town::Plan& plan) {
    double best=0.;
    for (const auto& city:plan.metro().metros()) {
        const auto height=plan.island().ground(city.centre);
        if (best>1. && height<150.) continue;
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        for (const auto& road:tile->streets.roads) {
            if (road.hood<=0 || road.sidewalk<1.45) continue;
            for (std::size_t k=1;k<road.pts.size();++k) {
                auto p=road.pts[k-1],q=road.pts[k];
                const double len=glm::distance(p,q);
                if (len<62.) continue;
                auto top=plan.island().ground(p),bottom=plan.island().ground(q);
                if (top<bottom) std::swap(p,q),std::swap(top,bottom);
                const double grade=(top-bottom)/len;
                if (grade<.038 || grade>.142) continue;
                const auto along=(q-p)/len;
                const auto eye=p+along*6.;
                double count=0.;
                for (const auto& plot:tile->plots)
                    if (town::segmentDistance(plot.centre,p,q)<29. && !plot.park) ++count;
                const double score=grade*std::min(count,16.)*(1.+.8*glm::smoothstep(100.,390.,top));
                if (score<=best) continue;
                best=score;
                view=camera(view,plan,eye,top+4.8,q,bottom+4.,62.f);
            }
        }
        if (best>=2.1) break;
    }
    return view;
}

struct Area {
    int homes=0,hoods=0;
    bool old=false;
    glm::dvec2 point{},front{};
};

inline View centre(View view,const town::Plan& plan) {
    const std::string_view kind(view.name);
    const bool heritage=kind=="district-heritage",jungle=kind=="district-jungle",desert=kind=="district-desert";
    double best=0.;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        std::array<Area,17> areas{};
        for (std::size_t i=1;i<tile->hoods.size();++i) {
            const auto& hood=tile->hoods[i];
            if (heritage && (!hood.oldTown || hood.mediterranean)) continue;
            if (!heritage && !desert && hood.oldTown) continue;
            const int index=jungle ? 0 : hood.districtGroup;
            if (!jungle && !index) continue;
            auto& area=areas[index];
            ++area.hoods;
            area.old=hood.oldTown;
            area.front=hood.u();
        }
        for (const auto& lot:tile->plots) {
            if (lot.hood<=0 || lot.park || lot.square || lot.civic || lot.site!=town::PublicSite::None) continue;
            const auto& hood=tile->hoods[lot.hood];
            auto& area=areas[jungle ? 0 : hood.districtGroup];
            if (!area.hoods) continue;
            ++area.homes;
            area.point+=lot.centre;
        }
        for (const auto& area:areas) {
            if (area.homes<32) continue;
            const double score=area.homes+220.*area.hoods+(desert && area.old ? 1500. : 0.);
            if (score<=best) continue;
            const auto centre=area.point/double(area.homes);
            const double level=plan.island().ground(centre);
            const glm::dvec2 across(-area.front.y,area.front.x);
            const auto angle=.87*area.front+.49*across;
            const double reach=jungle ? 118. : desert ? 178. : heritage ? 247. : 330.;
            const double height=jungle ? 59. : desert ? 153. : heritage ? 255. : 435.;
            view=camera(view,plan,centre-angle*reach,level+height,centre,level+8.,59.f);
            best=score;
        }
        if (best>(heritage ? 2750. : desert ? 2280. : jungle ? 1240. : 3000.)) break;
    }
    return view;
}

} // namespace districts

inline View districtView(View view,const town::Plan& plan) {
    const std::string_view name(view.name);
    if (name=="district-lake") return districts::lakeside(view,plan);
    if (name=="district-slope") return districts::hillside(view,plan);
    return districts::centre(view,plan);
}

} // namespace views
