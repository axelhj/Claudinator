#include "layout.hpp"

#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace town {
namespace {

bool cropLine(glm::dvec2& a, glm::dvec2& b, glm::dvec2 lo, glm::dvec2 hi) {
    const glm::dvec2 d = b - a;
    double begin = 0.0, end = 1.0;
    for (int axis = 0; axis < 2; ++axis) {
        if (std::abs(d[axis]) < 1e-8) {
            if (a[axis] < lo[axis] || a[axis] >= hi[axis]) return false;
            continue;
        }
        double t0 = (lo[axis] - a[axis]) / d[axis], t1 = (hi[axis] - a[axis]) / d[axis];
        if (t0 > t1) std::swap(t0, t1);
        begin = std::max(begin, t0);
        end = std::min(end, t1);
    }
    if (end - begin < 1e-7) return false;
    b = glm::clamp(a + end * d, lo, hi);
    a = glm::clamp(a + begin * d, lo, hi);
    return true;
}

void connectStreet(RoadNet& net, const terrain::Island& land, std::size_t collector, int town) {
    if (collector == 0) return;
    const auto& road = net.roads[collector];
    glm::dvec2 a, b;
    double best = 660.0;
    std::size_t target = net.roads.size(), segment = 0;
    for (const glm::dvec2 from : {road.pts.front(), road.pts.back()})
        for (std::size_t j = 0; j < collector; ++j) {
            const Road& next = net.roads[j];
            if (next.kind == RoadKind::Highway || next.kind == RoadKind::Street) continue;
            for (std::size_t k = 1; k < next.pts.size(); ++k) {
                const glm::dvec2 p = next.pts[k - 1], d = next.pts[k] - p;
                const double len2 = glm::dot(d, d);
                if (len2 < 1e-6) continue;
                const glm::dvec2 q = p + d * std::clamp(glm::dot(from - p, d) / len2, 0.0, 1.0);
                const double gap = glm::distance(from, q);
                if (gap > 8.0 && gap < best) a = from, b = q, best = gap, target = j, segment = k;
            }
        }
    if (target == net.roads.size()) return;
    for (int i = 0; i <= 8; ++i) {
        const glm::dvec2 p = glm::mix(a, b, i / 8.0);
        if (land.shore(p) < 70.0 || slopeAt(land, p) > 0.14) return;
    }
    auto& points = net.roads[target].pts;
    if (glm::distance(points[segment - 1], b) > 1e-6 && glm::distance(points[segment], b) > 1e-6)
        points.insert(points.begin() + std::ptrdiff_t(segment), b);
    net.roads.push_back({RoadKind::Collector, 9.0, 2.0, -1, false, {a, b}, 0, town});
}

LayoutTile buildTile(const Plan& plan, glm::ivec2 cell) {
    LayoutTile out{};
    out.cell = cell;
    const glm::dvec2 lo = glm::dvec2(cell) * kLayoutSize, hi = lo + kLayoutSize;
    const auto& metro = plan.metro();
    const auto* district = metro.tile(cell);
    RoadNet net;
    for (const std::size_t id : metro.roadsIn(cell)) {
        const MetroRoad& route = metro.roads()[id];
        glm::dvec2 a = route.a, b = route.b;
        if (!cropLine(a, b, lo, hi)) continue;
        const bool arterial = route.kind == MetroRoadKind::Arterial;
        net.roads.push_back({arterial ? RoadKind::Arterial : RoadKind::Highway, arterial ? 15.0 : kHighwayWidth,
                             arterial ? 2.5 : 0.0, -1, false, {a}, 0, metro.metros()[route.metro].town});
        const int steps = int(std::ceil(glm::distance(a, b) / 80.0));
        for (int k = 1; k < steps; ++k) net.roads.back().pts.push_back(glm::mix(a, b, double(k) / steps));
        net.roads.back().pts.push_back(b);
    }
    if (district && district->use != District::Docks && district->use != District::Airport) {
        const auto& land = plan.island();
        const int town = metro.metros()[district->metro].town;
        const auto zone = districtZone(district->use);
        const auto salt = rng::hash(plan.seed(), 0xD157, cell.x, cell.y);
        Rng r(salt);
        auto& hoods = out.hoods;
        hoods.push_back(plan.hoods().front());
        // Loose neighbourhoods. Their streets use the same generator as home.
        const int count = 4;
        const double pitch = kLayoutSize / count;
        for (int z = 0; z < count; ++z)
            for (int x = 0; x < count; ++x) {
                const double jx = r.uniform(0.39f, 0.61f), jz = r.uniform(0.39f, 0.61f);
                const glm::dvec2 p = lo + pitch * glm::dvec2(x + jx, z + jz);
                if (land.shore(p) < 180.0 || slopeAt(land, p) > 0.14 || plan.onAirfield(p, 200) ||
                    plan.nearRail(p, 180) || hoodAt(land, plan.hoods(), p).hood >= 0) continue;
                Neighbourhood hood;
                hood.centre = p;
                hood.town = town;
                hood.angle = double(r.below(12)) * std::numbers::pi / 12.0;
                hood.reach = pitch * r.uniform(0.46f, 0.57f);
                hood.zone = zone;
                hood.density = district->use == District::Upscale ? 0.55f : 0.9f;
                hood.dense = district->use == District::InnerResidential;
                hood.suburb = zone == grid::Zone::Residential && !hood.dense;
                if (zone == grid::Zone::Downtown) hood.centreReach = pitch * 0.41;
                hoods.push_back(hood);
            }
        for (int i = 1; i < int(hoods.size()); ++i) {
            std::optional<SquareSite> square;
            const std::size_t first = net.roads.size();
            for (Road& road : buildStreets(land, hoods, i, square, salt)) {
                if (road.pts.size() < 2) continue;
                for (auto& p : road.pts) p = glm::clamp(p, lo + 4.0, hi - 4.0);
                road.pts.erase(std::unique(road.pts.begin(), road.pts.end()), road.pts.end());
                if (road.pts.size() < 2) continue;
                road.town = town;
                net.roads.push_back(std::move(road));
            }
            if (first < net.roads.size()) connectStreet(net, land, first, town);
            if (square) net.squares.push_back(*square);
        }
        nodeCrossings(net, false);
        if (hoods.size() > 1) out.plots = buildPlots(land, hoods, net);
        std::erase_if(out.plots, [&](const Plot& p) {
            if (p.hood == 0 || p.square || p.civic) return true;
            for (int i = 0; i < 4; ++i) {
                const glm::dvec2 q = p.corner(i);
                if (q.x < lo.x || q.x >= hi.x || q.y < lo.y || q.y >= hi.y ||
                    plan.onAirfield(q, 4) || plan.nearRail(q, 10) || hoodAt(land, plan.hoods(), q).hood >= 0) return true;
            }
            return false;
        });
        for (std::uint32_t i = 0; i < out.plots.size(); ++i) {
            const auto& p = out.plots[i].centre;
            out.byCell[grid::key(grid::cellAt(p.x, p.y))].push_back(i);
        }
    }
    out.roads = std::move(net.roads);
    return out;
}

}  // namespace

grid::Zone districtZone(District district) {
    switch (district) {
        case District::Downtown: return grid::Zone::Downtown;
        case District::Midtown: case District::Commercial: return grid::Zone::Office;
        case District::Industrial: case District::Docks: return grid::Zone::Industrial;
        case District::InnerResidential: case District::Upscale: case District::Suburb: return grid::Zone::Residential;
        default: return grid::Zone::Rural;
    }
}

std::shared_ptr<const LayoutTile> LayoutCache::get(const Plan& plan, glm::ivec2 cell) const {
    const auto& metro = plan.metro();
    if (!metro.tile(cell) && metro.roadsIn(cell).empty()) return {};
    const std::uint64_t key = grid::pack(cell.x, cell.y);
    Shard& shard = shards_[rng::hash(plan.seed(), cell.x, cell.y) % shards_.size()];
    std::lock_guard lock(shard.mutex);
    if (const auto found = shard.entries.find(key); found != shard.entries.end()) {
        found->second.used = ++shard.clock;
        return found->second.tile;
    }
    if (shard.entries.size() == 24) {
        const auto old = std::min_element(shard.entries.begin(), shard.entries.end(),
            [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
        shard.entries.erase(old);
    }
    auto tile = std::make_shared<const LayoutTile>(buildTile(plan, cell));
    shard.entries.emplace(key, Entry{tile, ++shard.clock});
    return tile;
}

}  // namespace town
