#pragma once
#include "views.hpp"
#include "gen/vegetation.hpp"

namespace views {
inline View pondView(View v,const town::Plan& plan) {
    const auto& land=plan.island();
    double best=0.;
    const terrain::Pond* selected=nullptr;
    glm::dvec2 facing{};
    for (const auto& pond:land.ponds().all()) {
        if (!pond.urban) continue;
        const auto p=pond.centre;
        const auto lo=grid::cellAt(p.x-228.,p.y-228.), hi=grid::cellAt(p.x+228.,p.y+228.);
        double score=0.;
        glm::dvec2 direction{};
        for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
            for (auto i:plan.plotsIn({x,z})) {
                const auto offset=plan.plots()[i].centre-p;
                const double weight=std::max(0.,228.-glm::length(offset));
                direction+=offset*weight;
                score+=weight;
            }
        }
        score=(score+1.)*pond.half.x;
        if (score<best) continue;
        best=score;
        facing=glm::length(direction)>1. ? glm::normalize(direction) : pond.axis;
        selected=&pond;
    }
    if (!selected) return v;
    const auto& lake=*selected;
    const auto p=lake.centre;
    const auto lo=grid::cellAt(p.x-lake.reach()-8.,p.y-lake.reach()-8.);
    const auto hi=grid::cellAt(p.x+lake.reach()+8.,p.y+lake.reach()+8.);
    std::vector<glm::dvec2> trees;
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
        const auto plants=gen::plantCell(plan,{x,z},1);
        for (const auto& group:plants.groups) if (gen::hasImpostor(group.model)) {
            for (auto k=group.first;k<group.first+group.count;++k) {
                const auto q=plants.data[k].pos;
                trees.push_back(grid::cellOrigin({x,z})+glm::dvec2(q.x,q.z));
            }
        }
    }
    // Place the eye on foot beside the reeds, looking across the water
    // towards the town, with trees framing rather than hiding the view.
    double viewScore=-1e9;
    for (int j=0;j<48;++j) {
        const double a=j*6.283185307179586/48.;
        const auto rim=lake.edge({std::cos(a),std::sin(a)});
        const auto forward=glm::normalize(p-rim);
        const auto eye=rim-forward*6.5;
        double score=glm::dot(facing,forward)*12.;
        for (const auto t:trees) {
            const double gap=town::segmentDistance(t,eye,rim);
            score-=std::max(0.,8.-gap)*2.;
            if (glm::distance(t,rim)<9.) score+=.7;
        }
        if (score<=viewScore) continue;
        viewScore=score;
        v.pos={float(eye.x),2.15f,float(eye.y)};
        v.target={float(p.x),float(lake.depth+1.6f),float(p.y)};
        v.fov=52.f;
    }
    return v;
}
}
