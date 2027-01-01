#pragma once

#include "province_viaducts.hpp"
#include "province_routes.hpp"
#include "grid.hpp"
#include "rng.hpp"

#include <algorithm>
#include <array>
#include <unordered_map>
#include <cmath>

namespace town::province {

struct Level {
    double s,h,ceiling=0.;
    bool anchor=false;
    double ground=0.;
    double radius=0.,curvature=0.;

    double rounding(double distance) const {
        const auto d=std::max(0.,radius-distance);
        return curvature*d*d;
    }
};

// Take an occasional shallow saddle on piers, even where following
// the valley floor would have stayed inside the grade limit. Lift only
// the interior of a pin-free run. Both ends retain their original grade
// samples and Girders checks clearance across the entire deck.
inline void bridgeSaddles(std::vector<Level>& levels,std::size_t first,std::size_t last,
                          std::uint64_t seed) {
    constexpr std::size_t half=11; // 352 m each way at survey pitch
    for (auto k=first+half+4;k+half+4<last;++k) {
        const auto& bottom=levels[k];
        if (bottom.h>levels[k-1].h || bottom.h>=levels[k+1].h ||
            rng::hash(seed,int(bottom.s))%4) continue;
        const auto& a=levels[k-half];
        const auto& b=levels[k+half];
        const auto slope=(b.h-a.h)/(b.s-a.s);
        if (std::abs(slope)>.035) continue;
        const auto deck=[&](const Level& p){return a.h+slope*(p.s-a.s);};
        if (deck(bottom)-bottom.ground<12. || deck(bottom)-bottom.h<9.) continue;
        bool clear=true;
        for (auto j=k-half+1;j<k+half;++j) if (levels[j].h>deck(levels[j])) {
            clear=false;
            break;
        }
        if (!clear) continue;
        for (auto j=k-half+1;j<k+half;++j) levels[j].h=deck(levels[j]);
        k+=150; // leave a stretch of ordinary hillside between spans
    }
}

inline RoadProfile profile(const RoadNet& net,std::size_t index,const terrain::Island& land,
                           const auto& junctions,std::vector<Viaduct>& decks,
                           std::span<const Viaduct> reserved={},std::vector<glm::dvec2>* cuts=nullptr) {
    const auto& road=net.roads[index];
    constexpr double stride=32.;
    const double limit=gradeLimit(road.kind==RoadKind::Highway);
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
        // The flyover installer inserts both feet as vertices. Pin the
        // incoming and outgoing grades there before surveying the valleys.
        if (join!=junctions.end() && join->vertex==k) ++join;
        else if (std::none_of(reserved.begin(),reserved.end(),[&](const auto& v) {
            return std::abs(arc-v.s0)<.0001 || std::abs(arc-v.s1)<.0001;
        })) continue;
        if (!levels.empty() && !levels.back().anchor && levels.back().s>arc-3.) levels.pop_back();
        if (!levels.empty() && arc-levels.back().s<1.e-6) continue;
        anchors.push_back(levels.size());
        levels.push_back({arc,roadHeight(land,p),0.,true});
    }
    RoadProfile out;
    if (levels.size()<2) return out;
    for (auto& level:levels) level.ground=level.h;
    for (std::size_t j=1;j<anchors.size();++j) {
        const auto first=anchors[j-1],last=anchors[j];
        const auto a=levels[first],b=levels[last];
        const auto grade=std::max(limit,std::abs(b.h-a.h)/(b.s-a.s));
        for (auto k=first;k<=last;++k) levels[k].ceiling=levels[k].ground;
        const auto relax=[&](auto k,auto prior) {
            const auto& q=levels[prior];
            auto& p=levels[k];
            const double delta=grade*std::abs(p.s-q.s);
            p.h=std::min(p.h,q.h+delta);
            p.ceiling=std::max(p.ceiling,q.ceiling-delta);
        };
        for (auto k=first+1;k<last;++k) relax(k,k-1);
        for (auto k=last-1;k>first;--k) relax(k,k+1);
        for (auto k=first+1;k<last;++k) {
            auto& p=levels[k];
            const auto h=glm::mix(p.h,p.ceiling,.48);
            const auto lo=grade*(p.s-a.s),hi=grade*(b.s-p.s);
            p.h=std::min(std::clamp(h,a.h-lo,a.h+lo),b.h+hi);
            p.h=std::max(p.h,b.h-hi);
        }
        if (road.continental && road.kind==RoadKind::Highway && !road.crosstown)
            bridgeSaddles(levels,first,last,rng::hash(0x120E,int(road.pts.front().x),int(road.pts.front().y)));
    }
    for (std::size_t k=1;k+1<levels.size();++k) {
        auto& p=levels[k];
        if (p.anchor) continue;
        const auto& a=levels[k-1];
        const auto& b=levels[k+1];
        const double left=(p.h-a.h)/(p.s-a.s),right=(b.h-p.h)/(b.s-p.s);
        // A symmetric parabolic crest or sag meets both tangents with
        // matching slope. Its grade stays between those of the straight
        // segments, including when both are already at the grade limit.
        // Leave the pinned road junctions at their surveyed elevations.
        p.radius=.5*std::min(p.s-a.s,b.s-p.s);
        p.curvature=(right-left)*.25/p.radius;
    }
    // The survey already sampled the uncut centreline every 32 m.
    // Index only the stretches needing longer banks than ordinary roads.
    if (cuts && road.kind==RoadKind::Highway && road.town<0) for (const auto& p:levels) {
        if (p.ground-p.h<3.5) continue;
        const double lo=p.s-96.,hi=p.s+96.;
        if (cuts->empty() || lo>cuts->back().y) cuts->emplace_back(lo,hi);
        else cuts->back().y=hi;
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
        out.grade[i]=float(glm::mix(a.h,b.h,t)+a.rounding(s-a.s)+b.rounding(b.s-s));
    }
    for (auto i:anchors) {
        const auto a=levels[i];
        out.pins.emplace_back(a.s,a.h-out.baseHeight(a.s));
    }
    Girders(net,land,out,index,decks,reserved).survey(levels,anchors);
    return out;
}

// The opposite approach of a boundary gate is emitted first on the
// west and north. Reserve its anti-flicker layer even at the edge of a
// loaded window, where its mesh is not present yet. Otherwise the tiny
// offset can change several junctions inland on the next handoff.
inline void stableLayers(RoadNet& net) {
    std::unordered_map<std::uint64_t,std::array<std::uint8_t,2>> layers;
    const auto key=[](Point p) {
        return grid::pack(int(std::llround(p.x*10.)),int(std::llround(p.y*10.)));
    };
    for (auto& road:net.roads) {
        const bool fast=road.kind==RoadKind::Highway;
        if ((!fast && road.kind!=RoadKind::Arterial) || road.pts.size()<2) continue;
        if (road.town<0 && road.continental && !road.slip) {
            unsigned used=0;
            const auto p=road.pts.front(),delta=glm::abs(p-centre(cell(p)));
            const auto inward=road.pts[1]-p;
            if (std::max(delta.x,delta.y)==span*.5 && inward.x+inward.y>0.) used=1;
            for (auto q:road.pts) used|=layers[key(q)][fast];
            road.layer=0;
            while (road.layer<kMaxLayer && (used&(1u<<road.layer))) ++road.layer;
        }
        for (auto q:road.pts) layers[key(q)][fast]|=std::uint8_t(1u<<road.layer);
    }
}

}
