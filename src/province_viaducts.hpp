#pragma once

#include "roads.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace town::province {

// Keep the full-width survey at an existing overpass and ease back
// to the long-distance profile over the last 72 m of each approach.
inline constexpr double approachReach=96.;

class Girders {
    const Road& road_;
    const terrain::Island& land_;
    const RoadProfile& surface_;
    std::size_t index_;
    std::vector<Viaduct>& spans_;
    std::vector<double> arcs_;
    std::span<const Viaduct> reserved_;

    double clearance(double s) const {
        for (const auto& v:reserved_) if (s>=v.s0-approachReach && s<=v.s1+approachReach) return 0.;
        const auto i=std::size_t(std::upper_bound(arcs_.begin(),arcs_.end(),s)-arcs_.begin());
        if (!i || i>=arcs_.size()) return 0.;
        const auto a=road_.pts[i-1],axis=glm::normalize(road_.pts[i]-a);
        const auto p=a+axis*(s-arcs_[i-1]);
        const auto side=glm::dvec2(-axis.y,axis.x)*(road_.halfCorridor()+.6);
        const auto h=surface_.baseHeight(s);
        return h-std::max({land_.ground(p),land_.ground(p+side),land_.ground(p-side)});
    }

    void add(double start,double end,double peak) {
        const auto length=end-start;
        if (peak<=9. || length<32.) return;
        auto& deck=spans_.emplace_back();
        deck.road=index_;
        deck.s0=start;
        deck.s1=end;
        deck.h0=surface_.baseHeight(start);
        deck.h1=surface_.baseHeight(end);
        deck.ramp=std::min(5.,length*.05);
        deck.a0=start+deck.ramp;
        deck.a1=end-deck.ramp;
        deck.crossing=true;
        const int bays=int(std::ceil((deck.a1-deck.a0)/kPierSpacing));
        for (int k=0;k<=bays;++k)
            deck.piers.push_back(glm::mix(deck.a0,deck.a1,double(k)/bays));
    }

    void scan(double from,double to) {
        if (to-from<32.) return;
        if (arcs_.empty()) {
            arcs_.resize(road_.pts.size());
            for (std::size_t k=1;k<arcs_.size();++k)
                arcs_[k]=arcs_[k-1]+glm::distance(road_.pts[k-1],road_.pts[k]);
        }
        double start=-1.,last=-1.,peak=0.;
        for (double s=from;s<to;s+=8.) {
            const auto gap=clearance(s);
            if (gap>3.1) {
                if (start<0.) start=s;
                peak=std::max(peak,gap);
                last=s;
            } else if (start>=0.) {
                add(start,last,peak);
                start=-1.;
                peak=0.;
            }
        }
        // The coarse survey stops when the ground closes over the
        // road. Its final sample can already be inside the hillside.
        if (start>=0.) add(start,clearance(to)>3.1 ? to : last,peak);
    }

public:
    Girders(const RoadNet& net,const terrain::Island& land,const RoadProfile& profile,
            std::size_t index,std::vector<Viaduct>& spans,std::span<const Viaduct> reserved)
        : road_(net.roads[index]),land_(land),surface_(profile),index_(index),spans_(spans),reserved_(reserved) {}

    void survey(const auto& levels,const std::vector<std::size_t>& anchors) {
        for (std::size_t i=1;i<anchors.size();++i) {
            const auto first=anchors[i-1],last=anchors[i];
            const double lo=levels[first].s+45.,hi=levels[last].s-45.;
            if (hi-lo<32.) continue;
            double start=-1.,peak=0.;
            for (auto k=first+1;k<=last;++k) {
                const auto& p=levels[k];
                if (p.h-p.ground>2.8 && k!=last) {
                    if (start<0.) start=std::max(lo,levels[k-1].s);
                    peak=std::max(peak,p.h-p.ground);
                } else if (start>=0.) {
                    if (peak>7.) scan(start,std::min(hi,p.s));
                    peak=0.;
                    start=-1.;
                }
            }
        }
    }
};

}
