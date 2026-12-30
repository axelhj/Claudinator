#pragma once

#include "junction.hpp"
#include "roads.hpp"
#include "rng.hpp"

#include <algorithm>
#include <unordered_set>
#include <vector>

namespace town::blocks {

inline bool meetsNeighbourhood(const RoadNet& net,std::size_t link,std::size_t first,std::size_t end) {
    const auto& road=net.roads[link].pts;
    for (std::size_t i=first;i<end;++i) {
        const auto& street=net.roads[i];
        if (street.hood<=0) continue;
        for (std::size_t k=1;k<street.pts.size();++k)
            if (segmentCross(road.front(),road.back(),street.pts[k-1],street.pts[k])) return true;
    }
    return false;
}

struct Edge {
    JunctionKey a,b;
    Edge(glm::dvec2 p,glm::dvec2 q):a(p),b(q) { if (b<a) std::swap(a,b); }
    bool operator==(const Edge&) const=default;
    struct Hash {
        std::size_t operator()(const Edge& e) const { return rng::hash(0x71E5,e.a.x,e.a.z,e.b.x,e.b.z); }
    };
};

// Snapping two surveys to the same crossing sometimes leaves two surface
// roads running along exactly the same line. Keep one carriageway and the
// original approach on each side. Local tiles have no stored road indices
// yet, so splitting the extra run here also fixes the lane and walk graphs.
inline void uniqueStreetRuns(RoadNet& net) {
    std::unordered_set<Edge,Edge::Hash> seen;
    seen.reserve(net.roads.size()*4);
    using Index=std::pair<std::size_t,std::size_t>;
    std::vector<Index> duplicate;
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& road=net.roads[i];
        for (std::size_t k=1;k<road.pts.size();++k) {
            Edge edge(road.pts[k-1],road.pts[k]);
            if (edge.a==edge.b || !seen.insert(edge).second) duplicate.emplace_back(i,k);
        }
    }
    if (duplicate.empty()) return;
    auto next=duplicate.begin();
    std::vector<Road> streets;
    streets.reserve(net.roads.size()+duplicate.size());
    for (std::size_t i=0;i<net.roads.size();++i) {
        auto& road=net.roads[i];
        if (next==duplicate.end() || next->first!=i) {
            streets.push_back(std::move(road));
            continue;
        }
        std::size_t start=0;
        const auto keep=[&](std::size_t end) {
            if (end-start<2) return;
            auto& section=streets.emplace_back(road);
            section.pts.assign(road.pts.begin()+std::ptrdiff_t(start),road.pts.begin()+std::ptrdiff_t(end));
            if (end<road.pts.size()) section.deadEnd=false;
        };
        while (next!=duplicate.end() && next->first==i) {
            keep(next->second);
            start=next->second;
            ++next;
        }
        keep(road.pts.size());
    }
    net.roads=std::move(streets);
}

} // namespace town::blocks
