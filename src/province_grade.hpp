#pragma once

#include "province_viaducts.hpp"

#include <algorithm>
#include <cmath>

namespace town::province {

// Several thousand kilometres of country roads can share a planning
// window. Survey the centreline at civil alignment scale, then restore
// the four-metre grid for the terrain, tyre and road mesh consumers.
// Join anchors use exactly the same footprint as the local streets.
struct Level {
    double s,h,slope=0.;
    bool anchor=false;
    double ground=0.;
};

inline RoadProfile profile(RoadNet& net,std::size_t index,const terrain::Island& land,const auto& junctions) {
    const auto& road=net.roads[index];
    constexpr double stride=32.;
    const double limit=road.kind==RoadKind::Highway ? .066 : .084;
    std::vector<Level> levels;
    std::vector<std::size_t> anchors;
    double arc=0.,next=stride;
    auto join=junctions.begin();
    for (std::size_t k=0;k<road.pts.size();++k) {
        const auto p=road.pts[k];
        if (k) {
            const auto prior=road.pts[k-1];
            const double length=glm::distance(prior,p);
            while (next<arc+length) {
                if (levels.empty() || next>levels.back().s+3.) {
                    const auto q=glm::mix(prior,p,(next-arc)/length);
                    levels.push_back({next,land.ground(q)+.19});
                }
                next+=stride;
            }
            arc+=length;
        }
        if (join==junctions.end() || join->vertex!=k) continue;
        ++join;
        if (!levels.empty() && !levels.back().anchor && levels.back().s>arc-3.) levels.pop_back();
        if (!levels.empty() && arc-levels.back().s<1.e-6) continue;
        anchors.push_back(levels.size());
        levels.push_back({arc,roadHeight(land,p),0.,true});
    }
    RoadProfile out;
    if (levels.size()<2) return out;
    // Solve two slope envelopes, one cutting into rock and one filling
    // out the valley. Balance the two between hard junction constraints.
    for (auto& level:levels) level.ground=level.h;
    for (std::size_t j=1;j<anchors.size();++j) {
        const auto first=anchors[j-1],last=anchors[j];
        const auto a=levels[first],b=levels[last];
        const auto grade=std::max(limit,std::abs(b.h-a.h)/(b.s-a.s));
        // Borrow the unused slope slot for the upper envelope.
        for (auto k=first;k<=last;++k) levels[k].slope=levels[k].ground;
        const auto relax=[&](auto k,auto prior) {
            const auto& q=levels[prior];
            auto& p=levels[k];
            const double delta=grade*std::abs(p.s-q.s);
            p.h=std::min(p.h,q.h+delta);
            p.slope=std::max(p.slope,q.slope-delta);
        };
        for (auto k=first+1;k<last;++k) relax(k,k-1);
        for (auto k=last-1;k>first;--k) relax(k,k+1);
        for (auto k=first+1;k<last;++k) {
            auto& p=levels[k];
            const auto h=glm::mix(p.h,p.slope,.48);
            const auto lo=grade*(p.s-a.s),hi=grade*(b.s-p.s);
            p.h=std::min(std::clamp(h,a.h-lo,a.h+lo),b.h+hi);
            p.h=std::max(p.h,b.h-hi);
        }
        for (auto k=first;k<=last;++k) levels[k].slope=0.;
    }
    // Monotone cubic interpolation rounds the crests without overshoot.
    for (std::size_t k=1;k+1<levels.size();++k) {
        auto& p=levels[k];
        if (p.anchor) continue;
        const auto& a=levels[k-1];
        const auto& b=levels[k+1];
        const double left=(p.h-a.h)/(p.s-a.s),right=(b.h-p.h)/(b.s-p.s);
        if (left*right>0.) p.slope=2.*left*right/(left+right);
    }
    const auto count=std::size_t(std::ceil(arc/kGradeStep))+1;
    out.grade.resize(count);
    std::size_t k=1;
    for (std::size_t i=0;i<count;++i) {
        const auto s=std::min(arc,kGradeStep*i);
        while (k+1<levels.size() && levels[k].s<s) ++k;
        const auto& a=levels[k-1];
        const auto& b=levels[k];
        const auto d=b.s-a.s,t=(s-a.s)/d;
        out.grade[i]=float(glm::mix(a.h,b.h,t*t*(3.-2.*t))+
                           d*t*(1.-t)*(a.slope*(1.-t)-b.slope*t));
    }
    for (auto i:anchors) {
        const auto a=levels[i];
        out.pins.emplace_back(a.s,a.h-out.baseHeight(a.s));
    }
    Girders(net,land,out,index,net.viaducts).survey(levels,anchors);
    return out;
}

void surveyLevels(RoadNet& net);

}
