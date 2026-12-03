#include "layout.hpp"

#include "plan.hpp"
#include "noise.hpp"
#include "parking_sites.hpp"
#include "rng.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace town {
namespace {

void connectStreet(RoadNet& net, const Plan& plan, std::size_t collector, std::size_t targetBegin,
                   std::size_t targetEnd, int town, bool seam = false) {
    const auto& land = plan.island();
    const auto& road = net.roads[collector];
    glm::dvec2 a, b;
    double best = 660.0;
    std::size_t target = net.roads.size(), segment = 0;
    const std::array ends{road.pts.front(), road.pts.back()};
    for (const glm::dvec2 from : std::span(ends).subspan(seam ? 1 : 0))
        for (std::size_t j = targetBegin; j < targetEnd; ++j) {
            const Road& next = net.roads[j];
            if (next.kind == RoadKind::Highway || (!seam && next.kind == RoadKind::Street)) continue;
            if (seam && next.hood < 0 && next.kind != RoadKind::Arterial) continue;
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
        if (land.shore(p) < 70.0 || slopeAt(land, p) > 0.14 || plan.onAirfield(p, 20.0) ||
            plan.onHarbour(p, 20.0) || plan.nearRail(p, 25.0)) return;
    }
    auto& points = net.roads[target].pts;
    if (glm::distance(points[segment - 1], b) > 1e-6 && glm::distance(points[segment], b) > 1e-6)
        points.insert(points.begin() + std::ptrdiff_t(segment), b);
    net.roads.push_back({RoadKind::Collector, 9.0, 2.0, -1, false, {a, b}, 0, town});
}

}  // namespace

std::vector<Road> metroSeams(const Plan& plan, glm::ivec2 cell) {
    std::vector<Road> roads;
    const auto* district = plan.metro().tile(cell);
    const auto urban = [](const DistrictTile* d) {
        return d && d->use != District::Docks && d->use != District::Airport;
    };
    if (!urban(district)) return roads;
    const auto lo = glm::dvec2(cell) * kLayoutSize;
    for (const glm::ivec2 dir : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        const auto adjacent = cell + dir;
        const auto* neighbour = plan.metro().tile(adjacent);
        if (!urban(neighbour) || neighbour->metro != district->metro) continue;
        const bool horizontal = dir.x != 0;
        const auto base = glm::min(cell, adjacent);
        Rng r(rng::hash(plan.seed(), 0x5E4A, base.x, base.y, int(horizontal)));
        const glm::dvec2 normal(dir);
        for (float slot : {.19f, .51f, .82f}) {
            const double offset = (slot + r.uniform(-.045f, .045f)) * kLayoutSize;
            const glm::dvec2 tangent(-normal.y, normal.x);
            const auto across = glm::normalize(normal + tangent * double(r.uniform(-.22f, .22f)));
            const auto seam = lo + (horizontal ? glm::dvec2(dir.x > 0 ? kLayoutSize : 0.0, offset)
                                               : glm::dvec2(offset, dir.y > 0 ? kLayoutSize : 0.0));
            constexpr double reach = 350.0;
            const auto clear = [&](glm::dvec2 p) {
                return plan.island().shore(p) >= 180.0 && !plan.onAirfield(p, 40.0) &&
                       !plan.onHarbour(p, 35.0) && !plan.nearRail(p, 55.0);
            };
            bool build = true;
            double prior = plan.island().ground(seam - across * reach);
            for (int k = -8; k <= 8 && build; ++k) {
                const auto p = seam + across * (reach * k / 8.0);
                const double h = plan.island().ground(p);
                build = clear(p) && std::abs(h - prior) / (reach / 8.0) <= kMetroArterialGrade;
                prior = h;
            }
            if (!build) continue;
            const int town = plan.metro().metros()[district->metro].town;
            roads.push_back({RoadKind::Collector, 9.0, 2.0, -1, false,
                                 {seam, seam - across * (reach / 2.0), seam - across * reach}, 0, town});
        }
    }
    return roads;
}

District settlementDistrict(const Plan& plan, glm::ivec2 cell) {
    const auto at = layoutCentre(cell);
    Rng rng(rng::hash(plan.seed(), 0x5E771E, cell.x, cell.y));
    const float chance = rng.uniform();
    if (chance > .085f) return District::Rural;
    const auto& land = plan.island();
    const double trade = noise::fbm(rng::hash(plan.seed(), 0x7ADE), at / 23500.0, 3);
    if (chance > .025f + .06f * std::clamp(trade + .5, 0.0, 1.0) ||
        !plan.bounds().contains(grid::cellAt(at.x, at.y)) || land.shore(at) < 550.0 ||
        slopeAt(land, at) > .10 || hoodAt(land, plan.hoods(), at).hood >= 0 ||
        plan.onAirfield(at, 560.0) || plan.onHarbour(at, 440.0) || plan.nearRail(at, 440.0))
        return District::Rural;
    constexpr std::array types{District::Farmstead, District::Suburb, District::Upscale,
                               District::Industrial, District::Commercial};
    std::array weights{.48f, .33f, .08f, .07f, .04f};
    float total = 0.0f;
    for (std::size_t i = 0; i < types.size(); ++i) {
        for (const glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto* neighbour = plan.metro().tile(cell + d);
            const auto other = neighbour ? neighbour->use : District::Rural;
            const auto use = types[i];
            const bool farmTower = use == District::Farmstead && other == District::Downtown;
            const bool incompatible = (use == District::Industrial && other == District::Upscale) ||
                                      (use == District::Upscale && other == District::Industrial);
            weights[i] *= farmTower ? 0.0f : incompatible ? .08f : use == other ? 1.0f : .75f;
        }
        total += weights[i];
    }
    float pick = rng.uniform() * total;
    for (std::size_t i = 0; i < types.size(); ++i) {
        pick -= weights[i];
        if (pick < 0.0f) return types[i];
    }
    return District::Rural;
}

namespace {

LayoutTile buildTile(const Plan& plan, glm::ivec2 cell) {
    LayoutTile out{};
    out.cell = cell;
    const glm::dvec2 lo = glm::dvec2(cell) * kLayoutSize, hi = lo + kLayoutSize;
    const auto& metro = plan.metro();
    const auto* district = metro.tile(cell);
    const District use = district ? district->use : settlementDistrict(plan, cell);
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
    if (use == District::Farmstead) {
        const auto farm = plan.farmAt(layoutCentre(cell));
        const auto a = farm.site + farm.v * 44.0, b = a + farm.v * 135.0;
        if (layoutAt(a) == cell && layoutAt(b) == cell && plan.island().shore(b) > 160.0 &&
            slopeAt(plan.island(), a) < .10 && slopeAt(plan.island(), b) < .10)
            net.roads.push_back({RoadKind::Collector, 5.2, 0.0, -1, false, {a, b}, 0, 0});
    } else if (use != District::Rural && use != District::Docks && use != District::Airport) {
        const std::size_t seamBegin = net.roads.size();
        auto seams = metroSeams(plan, cell);
        for (auto& road : seams) net.roads.push_back(std::move(road));
        const std::size_t seamEnd = net.roads.size();
        const auto& land = plan.island();
        const int town = district ? metro.metros()[district->metro].town : 0;
        const bool tallDistrict = use == District::InnerResidential || use == District::Midtown;
        const auto zone = tallDistrict ? grid::Zone::Downtown : districtZone(use);
        const auto salt = rng::hash(plan.seed(), 0xD157, cell.x, cell.y);
        Rng r(salt);
        auto& hoods = out.hoods;
        hoods.push_back(plan.hoods().front());
        // Loose neighbourhoods. Their streets use the same generator as home.
        const int count = district ? 4 : use == District::Commercial ? 3 : use == District::Industrial ? 2 : 1;
        const double pitch = kLayoutSize / count;
        for (int z = 0; z < count; ++z)
            for (int x = 0; x < count; ++x) {
                const double jx = r.uniform(0.39f, 0.61f), jz = r.uniform(0.39f, 0.61f);
                const glm::dvec2 p = lo + pitch * glm::dvec2(x + jx, z + jz);
                if (land.shore(p) < 180.0 || slopeAt(land, p) > 0.14 || plan.onAirfield(p, 200) || plan.onHarbour(p, 180) ||
                    plan.nearRail(p, 180) || hoodAt(land, plan.hoods(), p).hood >= 0) continue;
                Neighbourhood hood;
                hood.centre = p;
                hood.town = town;
                hood.angle = double(r.below(12)) * std::numbers::pi / 12.0;
                hood.reach = district || count > 1 ? pitch * r.uniform(0.59f, 0.70f) : r.uniform(150.0f, 375.0f);
                hood.zone = zone;
                hood.density = use == District::Upscale ? 0.55f : use == District::Industrial ? 1.0f : 0.9f;
                hood.dense = use == District::InnerResidential;
                hood.village = !district && zone == grid::Zone::Residential && use != District::Upscale;
                hood.suburb = zone == grid::Zone::Residential && !hood.dense && !hood.village;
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
            const std::size_t end = net.roads.size();
            if (first < end) connectStreet(net, plan, first, 0, first, town);
            for (std::size_t j = first; j < end; ++j) {
                if (!district || !net.roads[j].deadEnd) continue;
                net.roads[j].deadEnd = false;
                connectStreet(net, plan, j, 0, first, town);
            }
            if (square) net.squares.push_back(*square);
        }
        const std::size_t localEnd = net.roads.size();
        for (std::size_t i = seamBegin; i < seamEnd; ++i)
            connectStreet(net, plan, i, seamEnd, localEnd, town, true);
        nodeCrossings(net, false);
        if (hoods.size() > 1) out.plots = buildPlots(land, hoods, net, true);
        std::erase_if(out.plots, [&](const Plot& p) {
            if (p.hood == 0 || p.square || p.civic) return true;
            for (int i = 0; i < 4; ++i) {
                const glm::dvec2 q = p.corner(i);
                if (q.x < lo.x || q.x >= hi.x || q.y < lo.y || q.y >= hi.y ||
                    plan.onAirfield(q, 4) || plan.onHarbour(q, 8) || plan.nearRail(q, 10) || hoodAt(land, plan.hoods(), q).hood >= 0) return true;
            }
            return false;
        });
        if (use != District::InnerResidential) reserveParking(out.plots, land);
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
    if (!metro.tile(cell) && metro.roadsIn(cell).empty() && settlementDistrict(plan, cell) == District::Rural) return {};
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

void MetroLayout::append(MetroLayout other) {
    for (const auto& [key, district] : other.districts_)
        if (districts_.contains(key)) return;
    const auto metroOffset = metros_.size(), roadOffset = roads_.size();
    for (auto& metro : other.metros_) metros_.push_back(std::move(metro));
    for (auto& [key, district] : other.districts_) {
        district.metro += metroOffset;
        districts_.emplace(key, district);
    }
    for (auto& road : other.roads_) {
        road.metro += metroOffset;
        roads_.push_back(road);
    }
    for (auto& [key, ids] : other.roadIndex_) {
        auto& existing = roadIndex_[key];
        for (const auto id : ids) existing.push_back(roadOffset + id);
    }
}

}  // namespace town
