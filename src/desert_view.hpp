#pragma once

#include "views.hpp"
#include "gen/vegetation.hpp"

namespace views {

// Select real, repeatable desert scenery for --region 7. Prefer a low
// dune field in front of a higher ridge so the windward faces read clearly.
inline View desertView(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    if (!land.desert()) return v;
    const auto absolute=[&](glm::dvec2 p,double y) {
        return glm::vec3(p.x,y-land.ground(p),p.y);
    };
    const std::string_view name=v.name;
    const auto interior=land.mainCentre()-126000.*land.beachDir();
    if (name=="oasis" && !land.ponds().all().empty()) {
        const terrain::Pond* lake=nullptr;
        double best=-1e9;
        for (const auto& pond:land.ponds().all()) {
            const double score=pond.half.x+30.*land.reliefWeight(pond.centre)-
                               .00024*glm::distance(interior,pond.centre);
            if (score>best) best=score,lake=&pond;
        }
        const auto side=glm::dvec2(-lake->axis.y,lake->axis.x);
        const auto p=lake->centre+side*(1.9*lake->half.y)-lake->axis*(.78*lake->half.x);
        return {v.name,absolute(p,lake->surface+47.),absolute(lake->centre,lake->surface+4.),52.f};
    }
    const glm::dvec2 wind(.8,.6),across(-.6,.8);
    const auto along=glm::normalize(wind*.67+across*.74);
    double best=-1.;
    auto at=interior;
    for (int j=-18;j<=18;++j) for (int i=-18;i<=18;++i) {
        const auto p=interior+glm::dvec2(i,j)*1180.;
        if (land.reliefWeight(p)<.98 || land.shore(p)<2400. || land.height(p)>156.) continue;
        double score=0.;
        for (int k=-1;k<=4;++k) {
            const auto q=p+along*(130.*k);
            score+=terrain::desert::relief(land.seed(),q,land.shore(q),land.height(q),land.reliefWeight(q));
        }
        score+=glm::clamp(land.height(p+along*2800.)*.065,0.,26.);
        if (score>best) at=p,best=score;
    }
    if (name=="cactus") {
        const auto cell=grid::cellAt(at.x,at.y);
        for (int n=0;n<12;++n) {
            const grid::CellCoord c{cell.x+n%4,cell.z+n/4};
            const auto plants=gen::plantCell(plan,c,0);
            for (const auto& group:plants.groups) if (group.model==gen::Model::Cactus) {
                for (auto k=group.first;k<group.first+group.count;++k) {
                    const auto& root=plants.data[k];
                    if (root.scale<.91f || root.scale>1.18f) continue;
                    const auto p=grid::cellOrigin(c)+glm::dvec2(root.pos.x,root.pos.z);
                    auto d=glm::dvec2(std::sin(root.yaw),std::cos(root.yaw));
                    if (glm::dot(d,along)>0.) d=-d;
                    const auto eye=p+6.6*d;
                    if (std::abs(land.ground(eye)-root.pos.y)>.92) continue;
                    return {v.name,absolute(eye,root.pos.y+1.65),absolute(p,root.pos.y+1.86),47.f};
                }
            }
        }
    }
    const auto eye=at-along*133.;
    return {v.name,absolute(eye,land.height(at)+71.),absolute(at+along*195.,land.height(at)-5.),47.f};
}

}
