#pragma once
#include "roads.hpp"
#include "grid.hpp"
#include <unordered_map>

namespace town {
inline void finalizeRoads(RoadNet& net, const terrain::Island& island, std::size_t townCount, bool onlyExistingGrades = false) {
    for (auto& deck : net.viaducts) deck.junctions.clear(), deck.piers.clear();
    finishHighway(net);
    // Late regional roads retain their terrain-following surface; refresh prior grades after noding.
    gradeRoads(net, island, onlyExistingGrades);
    net.lo = glm::dvec2(1e18), net.hi = glm::dvec2(-1e18);
    net.towns.assign(std::max<std::size_t>(townCount, 1), {});
    net.bounds.assign(net.roads.size(), {});
    for (std::size_t i = 0; i < net.roads.size(); ++i)
        for (const glm::dvec2 p : net.roads[i].pts) {
            const Road& r = net.roads[i];
            net.bounds[i].lo = glm::min(net.bounds[i].lo, p), net.bounds[i].hi = glm::max(net.bounds[i].hi, p);
            net.lo = glm::min(net.lo, p), net.hi = glm::max(net.hi, p);
            if (r.town < 0 || std::size_t(r.town) >= net.towns.size()) continue;
            RoadNet::Box& b = net.towns[std::size_t(r.town)];
            b.lo = glm::min(b.lo, p), b.hi = glm::max(b.hi, p);
        }
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> at;
    const auto key = [](glm::dvec2 p) { return grid::pack(std::int32_t(std::llround(p.x * 10.0)), std::int32_t(std::llround(p.y * 10.0))); };
    for (std::size_t i = 0; i < net.roads.size(); ++i)
        for (const glm::dvec2 p : net.roads[i].pts) at[key(p)].push_back(i);
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        unsigned used = 0;
        for (const glm::dvec2 p : net.roads[i].pts)
            for (const std::size_t o : at[key(p)])
                if (o < i && net.roads[o].kind == net.roads[i].kind) used |= 1u << net.roads[o].layer;
        int l = 0;
        while (l < kMaxLayer && (used >> l & 1u)) ++l;
        net.roads[i].layer = l;
    }
}
}
