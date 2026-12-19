#include "roads.hpp"

#include <algorithm>
#include "cmath"
#include <utility>

namespace town {
namespace {

struct RiverSpan {
    double foot0, bank0, bank1, foot1;
    double floor0, floor1, rise, score;
};

std::vector<double> roadArcs(const Road& road) {
    std::vector<double> arcs(road.pts.size());
    for (std::size_t i = 1; i < arcs.size(); ++i)
        arcs[i] = arcs[i - 1] + glm::distance(road.pts[i], road.pts[i - 1]);
    return arcs;
}

glm::dvec2 pointAt(const Road& road, const std::vector<double>& arcs, double at) {
    const auto i = std::size_t(std::lower_bound(arcs.begin() + 1, arcs.end(), at) - arcs.begin());
    return glm::mix(road.pts[i - 1], road.pts[i], (at - arcs[i - 1]) / (arcs[i] - arcs[i - 1]));
}

std::optional<RiverSpan> findSpan(const Road& road, const std::vector<double>& arcs, const terrain::Island& land, bool fallback) {
    std::optional<RiverSpan> best;
    for (std::size_t i = 1; i < road.pts.size(); ++i) {
        const auto start = road.pts[i - 1], end = road.pts[i];
        const double length = glm::distance(start, end);
        const double arc = arcs[i - 1];
        const double ramp = fallback ? 145.0 : 66.0;
        if (length < 1e-6) continue;
        const auto along = (end - start) / length;
        for (const auto& stream : land.watershed().reaches()) {
            if (stream.kind == terrain::Watercourse::Wetland) continue;
            const auto cross = segmentCross(start, end, stream.from.position, stream.to.position);
            if (!cross) continue;
            const auto flow = glm::normalize(stream.to.position - stream.from.position);
            const double normality = std::abs(along.x * flow.y - along.y * flow.x);
            if (normality < (fallback ? 0.48 : 0.76)) continue;
            const double half = glm::mix(stream.from.halfWidth, stream.to.halfWidth, cross->y);
            const double span = half / normality + 8.0;
            const double at = arc + cross->x * length;
            const double bank0 = at - span, bank1 = at + span;
            const double foot0 = bank0 - ramp, foot1 = bank1 + ramp;
            if (foot0 < 5.0 || foot1 > arcs.back() - 5.0) continue;
            const auto p0 = pointAt(road, arcs, bank0), p1 = pointAt(road, arcs, bank1);
            if (glm::distance(p0, p1) < 1.8 * span ||
                land.reservesWater(p0, 3.0) || land.reservesWater(p1, 3.0)) continue;
            const double h0 = roadHeight(land, pointAt(road, arcs, foot0));
            const double h1 = roadHeight(land, pointAt(road, arcs, foot1));
            const double grade = std::abs(h1 - h0) / (foot1 - foot0);
            if (grade > 0.05) continue;
            const double water = glm::mix(stream.from.surface, stream.to.surface, cross->y);
            const double needed = std::max({water + 3.2 + kDeckDepth, roadHeight(land, p0), roadHeight(land, p1)});
            const double rise = std::max(0.0, needed - std::min(h0, h1));
            if (1.25 * rise / ramp + grade > 0.13) continue;
            const double score = 2.0 * span + 100.0 * grade + 10.0 * rise;
            if (!best || score < best->score)
                best = RiverSpan{foot0, bank0, bank1, foot1, h0, h1, rise, score};
        }
    }
    return best;
}

}              

void addRiverBridges(RoadNet& net, const terrain::Island& land) {
    if (land.watershed().reaches().empty()) return;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        auto& road = net.roads[i];
        if (road.pts.size() < 2 || road.hood >= 0 || road.kind == RoadKind::Ring || road.sidewalk > 0.0)
            continue;
        if (std::any_of(net.viaducts.begin(), net.viaducts.end(), [i](const auto& bridge) { return bridge.road == i; }))
            continue;
        const auto arcs = roadArcs(road);
        auto span = findSpan(road, arcs, land, false);
        if (!span) span = findSpan(road, arcs, land, true);
        if (!span) continue;
        const auto& s = *span;
                                                                                         
        for (const double at : {s.foot1, s.bank1, s.bank0, s.foot0}) {
            const auto i = std::size_t(std::lower_bound(arcs.begin(), arcs.end(), at) - arcs.begin());
            if (std::abs(arcs[i] - at) < 1e-5 || std::abs(arcs[i - 1] - at) < 1e-5) continue;
            const double t = (at - arcs[i - 1]) / (arcs[i] - arcs[i - 1]);
            const auto p = glm::mix(road.pts[i - 1], road.pts[i], t);
            road.pts.insert(road.pts.begin() + std::ptrdiff_t(i), p);
        }
        Viaduct bridge;
        bridge.road = i;
        bridge.river = true;
        bridge.s0 = s.foot0;
        bridge.s1 = s.foot1;
        bridge.a0 = s.bank0;
        bridge.a1 = s.bank1;
        bridge.h0 = s.floor0;
        bridge.h1 = s.floor1;
        bridge.ramp = s.bank0 - s.foot0;
        bridge.rise = s.rise;
        road.grade.reset();
        net.viaducts.push_back(std::move(bridge));
    }
}

}                   
