#pragma once

#include "regional_stations.hpp"

namespace town::regional::running {

// A city can divert two arms of the line into the same valley. Reject
// an at-grade self-intersection before building the detailed rail index.
// Chords are at most 140 m, and the 50 m clearance covers their sag on
// the tightest permitted bend as well as either station's through track.
inline bool distinct(const Railway& r,Point& blocked) {
    constexpr std::size_t stride=6;
    const auto n=r.pts.size();
    std::unordered_map<std::uint64_t,std::vector<std::uint32_t>> bins;
    bins.reserve(n/4);
    for (std::size_t i=0;i<n;++i) {
        const auto a=r.pts[i];
        if (glm::dot(r.normalAt(i),r.normalAt(r.next(i)))<.994) { blocked=a; return false; }
        if (i%stride) continue;
        const auto b=r.pts[std::min(n,i+stride)%n];
        const auto lo=glm::min(a,b)-30.,hi=glm::max(a,b)+30.;
        const auto start=grid::cellAt(lo.x,lo.y),end=grid::cellAt(hi.x,hi.y);
        for (int z=start.z;z<=end.z;++z) for (int x=start.x;x<=end.x;++x) {
            auto& near=bins[grid::key({x,z})];
            for (auto k:near) {
                if (std::min(i-k,n+k-i)<3*stride) continue;
                const auto p=r.pts[k],q=r.pts[k+stride];
                if (segmentCross(a,b,p,q) || segmentDistance(a,p,q)<50. || segmentDistance(b,p,q)<50. ||
                    segmentDistance(p,a,b)<50. || segmentDistance(q,a,b)<50.) {
                    blocked=a;
                    return false;
                }
            }
            near.push_back(std::uint32_t(i));
        }
    }
    return true;
}

}
