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

inline const town::Waterfront* featuredWalk(const town::Plan& plan,std::string_view name) {
    using Rim=terrain::Pond::Rim;
    const auto kind=name=="boardwalk-canal" ? Rim::Canal : name=="boardwalk-dam" ? Rim::Dam : Rim::Natural;
    std::vector<std::pair<double,unsigned>> byDistance;
    const auto lakes=plan.island().ponds().all();
    const auto& walks=plan.waterfronts();
    for (unsigned i=0;i<lakes.size();++i) {
        const auto& lake=lakes[i];
        if (lake.rim!=kind || (!lake.urban && kind!=Rim::Dam)) continue;
        byDistance.emplace_back(glm::length(lake.centre),i);
    }
    std::sort(byDistance.begin(),byDistance.end());
    const town::Waterfront* fallback=nullptr;
    for (const auto& [distance,i]:byDistance) {
        const auto p=lakes[i].centre;
        for (auto id:walks.in(grid::cellAt(p.x,p.y))) {
            const auto* site=walks.find(plan,id);
            if (!site || site->pond!=i) continue;
            if (kind!=Rim::Natural || (site->entrances.size()>1 && site->bays.size()>=4 &&
                site->entrances.front().sidewalk)) return site;
            if (!fallback) fallback=site;
            if (distance>100000.) return fallback;
        }
    }
    return fallback;
}

inline View boardwalkView(View v,const town::Plan& plan) {
    const std::string_view name=v.name;
    const auto* site=featuredWalk(plan,name);
    if (!site) return pondView(v,plan);
    const auto& land=plan.island();
    const auto& lake=land.ponds().all()[site->pond];
    const auto put=[&](glm::dvec2 p,double h) {
        return glm::vec3(p.x,site->height+h-land.ground(p),p.y);
    };
    const auto& ring=site->ring;
    const auto& gate=ring[site->entrances.front().station];
    const auto radius=lake.half.x;
    const auto side=glm::dvec2(-lake.axis.y,lake.axis.x);
    if (name=="boardwalk-overview")
        return {v.name,put(lake.centre+gate.outward*(1.56*radius),2.65*radius),put(lake.centre,0),58.f};
    if (name=="boardwalk-canal")
        return {v.name,put(lake.centre-lake.axis*(1.64*radius)+side*(.29*radius),radius*.88),put(lake.centre,0),55.f};
    if (name=="boardwalk-dam")
        return {v.name,put(lake.centre-lake.axis*(.14*radius)-side*(.39*radius),radius*.22),
                       put(lake.centre+lake.axis*(.77*radius),0.),58.f};
    if (name=="boardwalk-pier")
        return {v.name,put(lake.centre,2.1),put(gate.at,1.3),53.f};
    const auto index=site->bays.empty() ? site->entrances.front().station : site->bays.front().station;
    const auto& stall=ring[index];
    const auto& eye=ring[(index+ring.size()-4)%ring.size()];
    return {v.name,put(eye.edge(-.38),1.83),put(stall.edge(1.38),1.32),69.f};
}
}
