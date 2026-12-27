#pragma once

#include "roads.hpp"
#include <algorithm>
#include <cmath>

namespace town {

// Try to carry short cul-de-sacs round the block. Reject awkward turns,
// crossings and lanes that would squeeze between nearby roads.
template<class Context>
bool coastalLinkFits(const Context& c, glm::dvec2 a, glm::dvec2 b) {
    for (const auto& road : c.streets)
        for (std::size_t k=1; k<road.pts.size(); ++k) {
            const auto u=road.pts[k-1], v=road.pts[k];
            if ((a==u && b==v) || (a==v && b==u)) return false;
            if (a==u || a==v || b==u || b==v) continue;
            const double clear=road.halfCorridor()+6.;
            if (segmentCross(a,b,u,v) || segmentDistance(u,a,b)<clear || segmentDistance(v,a,b)<clear ||
                segmentDistance(a,u,v)<clear || segmentDistance(b,u,v)<clear) return false;
        }
    const double length=glm::distance(a,b);
    const int steps=int(std::ceil(length/7.));
    double previous=c.island.height(a);
    for (int k=1; k<=steps; ++k) {
        const auto p=glm::mix(a,b,double(k)/steps);
        const double height=c.island.height(p);
        if (!c.ok(p) || c.island.reservesWater(p,15.) || std::abs(previous-height)>.102*length/steps) return false;
        previous=height;
    }
    return true;
}

template<class Context>
void joinCoastalStreets(Context& c) {
    const auto& hood=c.hoods[std::size_t(c.hood)];
    if (c.island.shore(hood.centre)>1700.+hood.reach || hood.zone!=grid::Zone::Residential) return;
    auto& roads=c.streets;
    const auto count=roads.size();
    int blind=0;
    for (const auto& r:roads)
        if (r.deadEnd && r.kind==RoadKind::Street && c.island.shore(r.pts.back())<1700.) ++blind;
    // The collector ends also contribute to the total, so reconnect
    // slightly more than a fifth of the smaller streets.
    int remaining=int(std::round(blind*.22));
    for (std::size_t i=0; i<count && remaining>0; ++i) {
        const auto& r=roads[i];
        if (!r.deadEnd || r.kind!=RoadKind::Street || c.island.shore(r.pts.back())>=1700.) continue;
        const auto a=r.pts.back(), forward=glm::normalize(a-r.pts[r.pts.size()-2]);
        double best=1e9;
        std::size_t target=count;
        glm::dvec2 goal{};
        for (std::size_t j=0; j<count; ++j) {
            if (i==j) continue;
            const auto& line=roads[j].pts;
            for (std::size_t k=1; k<line.size(); ++k) {
                const auto b=line[k];
                const double length=glm::distance(a,b);
                if (length<24. || length>140.) continue;
                const auto dir=(b-a)/length;
                const double turn=glm::dot(dir,forward);
                if (turn<-.15) continue;
                const bool pair=k+1==line.size() && roads[j].deadEnd;
                if (glm::dot(dir,glm::normalize(line[k-1]-b))<-.23) continue;
                if (!pair && (k+1==line.size() || glm::dot(dir,glm::normalize(line[k+1]-b))<-.23)) continue;
                const double score=length-22.*turn-(pair ? 36. : 0.);
                if (score>=best || !coastalLinkFits(c,a,b)) continue;
                best=score;
                target=j;
                goal=b;
            }
        }
        if (target==count) continue;
        if (goal==roads[target].pts.back() && roads[target].deadEnd) {
            roads[target].deadEnd=false;
            --remaining;
        }
        roads[i].deadEnd=false;
        --remaining;
        roads.push_back({RoadKind::Street,r.width,r.sidewalk,c.hood,false,{a,goal}});
    }
}

}
