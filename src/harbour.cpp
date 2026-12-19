#include "harbour.hpp"

#include "airfields.hpp"
#include "metro.hpp"
#include "neighbourhood.hpp"
#include "roads.hpp"
#include "route.hpp"
#include "towns.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace town {
namespace {

std::vector<glm::dvec2> sampleCoast(const terrain::Island& land, glm::dvec2 centre, double radius, int samples) {
    std::vector<glm::dvec2> coast;
    for (int i = 0; i < samples; ++i) {
        const double a = 2.0 * std::numbers::pi * i / samples;
        const glm::dvec2 dir(std::cos(a), std::sin(a));
        double lo = radius * 0.4, hi = lo + radius * 0.09;
        for (; hi <= radius * 1.65 && land.shore(centre + dir * hi) >= 0.0; hi += radius * 0.09) lo = hi;
        if (hi > radius * 1.65 || land.shore(centre + dir * lo) < 0.0) continue;
        for (int j = 0; j < 17; ++j) {
            const double mid = (lo + hi) * 0.5;
            if (land.shore(centre + dir * mid) >= 0.0) lo = mid;
            else hi = mid;
        }
        coast.push_back(centre + dir * ((lo + hi) * 0.5));
    }
    return coast;
}

std::optional<Harbour> candidate(const terrain::Island& land, grid::Bounds bounds, glm::dvec2 p,
                                 HarbourKind kind, const std::vector<Neighbourhood>& hoods,
                                 const std::vector<Airfield>& airfields) {
    const auto shoreDiff = [&](glm::dvec2 d) { return land.shore(p - d) - land.shore(p + d); };
    const glm::dvec2 gradient(shoreDiff({24, 0}), shoreDiff({0, 24}));
    if (glm::length(gradient) < 5.0) return {};
    const bool terminal = kind == HarbourKind::Terminal;
    const Harbour h{kind, p, glm::normalize(gradient), terminal ? 190.0 : 79.0,
                    terminal ? 142.0 : 67.0, terminal ? 3.25 : 2.05};
    for (const double x : {-h.halfWidth, 0.0, h.halfWidth}) {
        if (land.shore(h.at(x, 100.0)) > -18.0 || land.shore(h.at(x, -h.yardDepth)) < 28.0) return {};
        for (const double z : {-h.yardDepth - 35.0, -h.yardDepth * 0.5, 0.0}) {
            const glm::dvec2 at = h.at(x, z);
            if (!bounds.contains(grid::cellAt(at.x, at.y)) || glm::length(at) < 1050.0 || land.ground(at) > 22.0 ||
                hoodAt(land, hoods, at).hood >= 0) return {};
            for (const Airfield& a : airfields)
                if (a.covers(at, 95.0)) return {};
        }
    }
    return h;
}

double approachDistance(const std::vector<Town>& towns, glm::dvec2 p) {
    double nearest = 1e5;
    for (const Town& t : towns) {
        nearest = std::min(nearest, glm::distance(p, t.centre));
        for (std::size_t k = 1; k < t.route.size(); ++k)
            nearest = std::min(nearest, segmentDistance(p, t.route[k - 1], t.route[k]));
    }
    return nearest;
}

}              

std::vector<Harbour> placeHarbours(terrain::Island& land, grid::Bounds bounds, const std::vector<Neighbourhood>& hoods,
                                  const std::vector<Airfield>& airfields, const std::vector<Town>& towns,
                                  const MetroLayout& metro) {
    auto coast = sampleCoast(land, land.centre(), terrain::kIslandRadius, 120);
    const auto mainland = sampleCoast(land, land.mainCentre(), land.mainlandRadius(), 360);
    coast.insert(coast.end(), mainland.begin(), mainland.end());
    std::vector<glm::dvec2> docks;
    for (const auto& [key, tile] : metro.districts())
        if (tile.use == District::Docks) docks.push_back(layoutCentre(tile.cell));
    std::vector<Harbour> out;
    for (const auto kind : {HarbourKind::Terminal, HarbourKind::Marina}) {
        double best = std::numeric_limits<double>::infinity();
        std::optional<Harbour> chosen;
        for (const auto p : coast) {
            if (!out.empty() && glm::distance(out.front().shore, p) < 480.0) continue;
            const auto h = candidate(land, bounds, p, kind, hoods, airfields);
            if (!h) continue;
            double nearDock = 15000.0;
            for (const auto q : docks) nearDock = std::min(nearDock, glm::distance(q, p));
            const double score = approachDistance(towns, h->gate()) + 0.23 * nearDock +
                                 42.0 * std::abs(land.ground(h->gate()) - h->deck) +
                                 (out.empty() ? 0.0 : 0.18 * glm::distance(out.front().shore, p));
            if (score < best) best = score, chosen = h;
        }
        if (chosen) out.push_back(*chosen);
    }
    for (const Harbour& h : out) {
        land.level({h.at(0.0, -0.5 * (h.yardDepth - 4.0)), h.along(), {h.halfWidth, 0.5 * (h.yardDepth + 4.0)},
                    h.deck - 0.12, 45.0});
        if (h.terminal())
            land.level({h.at(0.0, 87.0), h.along(), {h.halfWidth + 18.0, 40.0}, -12.0, 32.0});
        else
            land.level({h.at(0.0, 61.0), h.along(), {h.halfWidth, 27.0}, -3.2, 20.0});
    }
    return out;
}

void linkHarbours(RoadNet& net, const terrain::Island& land, std::vector<Harbour>& harbours) {
    struct Join { double distance; std::size_t road, segment; glm::dvec2 p; };
    for (Harbour& h : harbours) {
        const glm::dvec2 gate = h.gate();
        std::vector<Join> joins;
        for (std::size_t i = 0; i < net.roads.size(); ++i) {
            const Road& r = net.roads[i];
            if (r.kind == RoadKind::Highway) continue;
            Join best{7000.0, i, 0, {}};
            for (std::size_t k = 1; k < r.pts.size(); ++k) {
                const auto p = closestOnSegment(gate, r.pts[k - 1], r.pts[k]);
                const double distance = glm::distance(p, gate);
                if (distance < best.distance && distance > 12.0 && !h.covers(p))
                    best = {distance, i, k, p};
            }
            if (best.segment) joins.push_back(best);
        }
        std::stable_sort(joins.begin(), joins.end(), [](const Join& a, const Join& b) { return a.distance < b.distance; });
        for (std::size_t i = 0; i < std::min(std::size_t(12), joins.size()); ++i) {
            const Join& join = joins[i];
            auto path = routeOverLand(land, gate, join.p, [](glm::dvec2) { return 0.0; });
            if (path.size() < 2) continue;
            auto& target = net.roads[join.road].pts;
            const auto a = target[join.segment - 1], b = target[join.segment];
            if (glm::distance(join.p, a) < 1.0) path.back() = a;
            else if (glm::distance(join.p, b) < 1.0) path.back() = b;
            else target.insert(target.begin() + std::ptrdiff_t(join.segment), join.p);
            Road road{RoadKind::Arterial, kCountryWidth, 0.0, -1, false, std::move(path)};
            road.town = -1;
            net.roads.push_back(std::move(road));
            h.roadAccess = true;
            break;
        }
    }
}

}                   
