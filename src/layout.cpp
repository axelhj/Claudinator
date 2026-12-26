#include "layout.hpp"
#include "plan.hpp"
#include "regional_style.hpp"
#include "noise.hpp"
#include "parking_sites.hpp"
#include "rng.hpp"
#include "road_components.hpp"
#include "street_setback.hpp"
#include "village_tile.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace town {
namespace {
struct BridgeReservation {
    glm::dvec2 a, b;
    double width;
};
std::vector<BridgeReservation> bridgeReservations(const Plan& plan, glm::dvec2 lo, glm::dvec2 hi) {
    std::vector<BridgeReservation> out;
    for (const auto& deck : plan.roads().viaducts) {
        if (!deck.river || !plan.roads().near(deck.road, (lo + hi) * 0.5, kLayoutSize)) continue;
        const auto& road = plan.roads().roads[deck.road];
        double arc = 0.0;
        for (std::size_t i = 1; i < road.pts.size() && arc < deck.s1; ++i) {
            const auto a = road.pts[i - 1], b = road.pts[i];
            const double length = glm::distance(a, b), end = arc + length;
            if (end > deck.s0 && length > 0.0) {
                const auto from = glm::mix(a, b, std::clamp((deck.s0 - arc) / length, 0.0, 1.0));
                const auto to = glm::mix(a, b, std::clamp((deck.s1 - arc) / length, 0.0, 1.0));
                out.push_back({from, to, road.halfCorridor() + 16.0});
            }
            arc = end;
        }
    }
    return out;
}
void connectStreet(RoadNet& net, const Plan& plan, std::size_t collector, std::size_t targetBegin,
                   std::size_t targetEnd, int town, bool seam = false) {
    const auto& land = plan.island();
    const auto& road = net.roads[collector];
    glm::dvec2 a, b;
    double best = 660.0;
    std::size_t target = net.roads.size(), segment = 0;
    for (const bool back : {false, true}) {
        if (seam && !back) continue;                                               
        const auto from = back ? road.pts.back() : road.pts.front();
        const auto along = glm::normalize(from - (back ? road.pts[road.pts.size() - 2] : road.pts[1]));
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
                if (gap <= 8.0 || gap >= best) continue;
                const auto link = (q - from) / gap;
                if (glm::dot(along, link) < 0.26) continue;
                if (std::abs(glm::dot(glm::normalize(d), link)) > 0.91) continue;
                a = from, b = q, best = gap, target = j, segment = k;
            }
        }
    }
    if (target == net.roads.size()) return;
    for (int i = 0; i <= 8; ++i) {
        const glm::dvec2 p = glm::mix(a, b, i / 8.0);
        if (land.shore(p) < 70.0 || plan.waterReserved(p, 14.0) || slopeAt(land, p) > 0.14 || plan.onAirfield(p, 20.0) ||
            plan.onHarbour(p, 20.0) || plan.nearRail(p, 25.0)) return;
    }
    auto& points = net.roads[target].pts;
    if (glm::distance(points[segment - 1], b) > 1e-6 && glm::distance(points[segment], b) > 1e-6)
        points.insert(points.begin() + std::ptrdiff_t(segment), b);
    net.roads.push_back({RoadKind::Collector, 9.0, 2.0, -1, false, {a, b}, 0, town});
}
// Local layout roads are loaded by tile, so a connection must stay in the tile
// and use an existing vertex of the persistent road network.
bool connectOutlyingStreets(RoadNet& net, const Plan& plan, glm::ivec2 cell, std::size_t first, bool dirt = false) {
    if (first == net.roads.size()) return false;
    const auto lo = glm::dvec2(cell) * kLayoutSize, hi = lo + kLayoutSize;
    const auto centre = (lo + hi) * 0.5;
    struct Link { double distance; glm::dvec2 local, network; std::size_t road; };
    std::vector<Link> links;
    const auto& roads = plan.roads();
    for (std::size_t i = 0; i < roads.roads.size(); ++i) {
        const auto& main = roads.roads[i];
        if (main.kind == RoadKind::Highway || main.dirt || !plan.roadHasAccess(i) || !roads.near(i, centre, kLayoutSize)) continue;
        for (const auto p : main.pts) {
            if (glm::any(glm::lessThanEqual(p, lo + 1.0)) || glm::any(glm::greaterThanEqual(p, hi - 1.0))) continue;
            for (std::size_t j = first; j < net.roads.size(); ++j) {
                const auto& road = net.roads[j];
                for (const auto end : {road.pts.front(), road.pts.back()}) {
                    const double distance = glm::distance(p, end);
                    if (distance < 1350.0) links.push_back({distance, end, p, j});
                }
            }
        }
    }
    std::stable_sort(links.begin(), links.end(), [](const auto& a, const auto& b) { return a.distance < b.distance; });
    for (std::size_t i = 0; i < std::min(links.size(), std::size_t(32)); ++i) {
        const auto& link = links[i];
        if (link.distance < 1e-6) {
            retainConnectedRoads(net, first, link.road);
            return true;
        }
        const auto& land = plan.island();
        const int steps = std::max(2, int(std::ceil(link.distance / 28.0)));
        std::vector<glm::dvec2> path{link.local};
        double last = land.ground(link.local);
        for (int j = 1; j <= steps; ++j) {
            const auto p = glm::mix(link.local, link.network, double(j) / steps);
            const double height = land.ground(p);
            if (std::abs(height - last) > .10 * link.distance / steps ||
                land.shore(p) < 70.0 || plan.waterReserved(p, 22.0) || plan.onAirfield(p, 35.0) ||
                plan.onHarbour(p, 25.0) || plan.nearRail(p, 28.0)) break;
            path.push_back(p);
            last = height;
        }
        if (path.size() != std::size_t(steps + 1)) continue;
        net.roads.push_back({dirt ? RoadKind::Collector : RoadKind::Arterial, dirt ? 4.2 : kCountryWidth,
                             0.0, -1, false, std::move(path)});
        net.roads.back().dirt = dirt;
        retainConnectedRoads(net, first, net.roads.size() - 1);
        return true;
    }
    return false;
}
}              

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
    if (plan.villageAt(cell) >= 0) return District::Suburb;
    const auto at = layoutCentre(cell);
    if (plan.island().massif().reserves(at, kLayoutSize * 0.71) ||
        plan.metro().reserveAt(cell) != ReserveUse::None) return District::Rural;
    if (const auto& lake = plan.lake();
        lake && glm::all(glm::lessThan(at - kLayoutSize * 0.5, lake->hi)) &&
                glm::all(glm::greaterThan(at + kLayoutSize * 0.5, lake->lo))) return District::Rural;
    Rng rng(rng::hash(plan.seed(), 0x5E771E, cell.x, cell.y));
    const float chance = rng.uniform();
    if (chance > .14f) return District::Rural;
    const auto& land = plan.island();
    const double trade = noise::fbm(rng::hash(plan.seed(), 0x7ADE), at / 23500.0, 3);
    if (chance > .045f + .095f * std::clamp(trade + .5, 0.0, 1.0) ||
        !plan.bounds().contains(grid::cellAt(at.x, at.y)) || land.shore(at) < 550.0 ||
        slopeAt(land, at) > .15 || hoodAt(land, plan.hoods(), at).hood >= 0 ||
        plan.onAirfield(at, 560.0) || plan.onHarbour(at, 440.0) || plan.nearRail(at, 440.0))
        return District::Rural;
    constexpr std::array types{District::Farmstead, District::Suburb, District::Upscale};
    std::array weights{.38f, .49f, .13f};
    float total = 0.0f;
    for (std::size_t i = 0; i < types.size(); ++i) {
        for (const glm::ivec2 d : {glm::ivec2{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const auto* neighbour = plan.metro().tile(cell + d);
            weights[i] *= plan.cityPlan().adjacency(types[i], neighbour ? neighbour->use : District::Rural);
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
    const District use = out.use = district ? district->use : settlementDistrict(plan, cell);
    RoadNet& net = out.streets;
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
    const std::size_t first = net.roads.size();
    if (const int hood = plan.villageAt(cell); hood >= 0) return villageTile(plan, std::move(out), hood);
    if (use == District::Farmstead) {
        const auto farm = plan.farmAt(layoutCentre(cell));
        const auto a = farm.site + farm.v * 44.0, b = a + farm.v * 135.0;
        if (layoutAt(a) == cell && layoutAt(b) == cell && plan.island().shore(b) > 160.0 &&
            slopeAt(plan.island(), a) < .10 && slopeAt(plan.island(), b) < .10) {
            net.roads.push_back({RoadKind::Collector, 4.2, 0.0, -1, false, {a, b}, 0, 0});
            net.roads.back().dirt = true;
        }
        if (!connectOutlyingStreets(net, plan, cell, first, true)) {
            net.roads.resize(first);
            out.use = District::Rural;
        }
    } else if (use != District::Rural && use != District::Docks && use != District::Airport) {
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
        const auto* park = plan.metroPark(cell);
        hoods.push_back(plan.hoods().front());
        const int count = district ? 4 : use == District::Commercial ? 3 : use == District::Industrial ? 2 : 1;
        const double pitch = kLayoutSize / count;
        for (int z = 0; z < count; ++z)
            for (int x = 0; x < count; ++x) {
                const double jx = r.uniform(0.39f, 0.61f), jz = r.uniform(0.39f, 0.61f);
                const glm::dvec2 p = lo + pitch * glm::dvec2(x + jx, z + jz);
                if ((park && park->coverage(p) > 0.35f) || (district && metro.builtCoverage(p) < .15f)) continue;
                if (land.shore(p) < 180.0 || slopeAt(land, p) > (zone == grid::Zone::Residential ? kMaxBuildSlope : .14) || plan.onAirfield(p, 200) || plan.onHarbour(p, 180) ||
                    plan.nearRail(p, 180) || hoodAt(land, plan.hoods(), p).hood >= 0) continue;
                Neighbourhood hood;
                hood.centre = p;
                hood.town = town;
                hood.angle = double(r.below(12)) * std::numbers::pi / 12.0;
                hood.reach = district || count > 1 ? pitch * r.uniform(0.59f, 0.70f) : r.uniform(150.0f, 375.0f);
                hood.zone = zone;
                hood.mediterranean = district && zone!=grid::Zone::Industrial &&
                    mediterraneanSun(plan,metro.metros()[district->metro].centre)>.5f;
                hood.oldTown = hood.mediterranean && zone==grid::Zone::Downtown &&
                    (use!=District::Downtown || (x+2*z+int(salt%4))%4!=0);
                hood.density = use == District::Upscale ? 0.55f : use == District::Industrial ? 1.0f : 0.9f;
                if (hood.oldTown) hood.density=1.15f;
                hood.dense = use == District::InnerResidential;
                hood.village = !district && zone == grid::Zone::Residential && use != District::Upscale;
                hood.suburb = zone == grid::Zone::Residential && !hood.dense && !hood.village;
                if (hood.suburb) {
                    hood.reach *= 1.06 + .2*double(rng::hash(salt,x,z)%101)/100.;
                    if (district && use==District::Suburb && slopeAt(land,p)<.08) hood.density=1.05f;
                }
                if (zone == grid::Zone::Downtown) hood.centreReach = pitch * 0.41;
                hoods.push_back(hood);
            }
        const StreetSetback setback(plan.roads(),(lo+hi)*.5,kLayoutSize);
        for (int i = 1; i < int(hoods.size()); ++i) {
            std::optional<SquareSite> square;
            const std::size_t first = net.roads.size();
            for (Road& road : buildStreets(land, hoods, i, square, salt)) {
                if (road.pts.size() < 2) continue;
                for (auto& p : road.pts) p = glm::clamp(p, lo + 4.0, hi - 4.0);
                road.pts.erase(std::unique(road.pts.begin(), road.pts.end()), road.pts.end());
                if (road.pts.size() < 2) continue;
                setback.trim(road);
                if (road.pts.size()<2) continue;
                road.town = town;
                net.roads.push_back(std::move(road));
            }
            if (first < net.roads.size()) connectStreet(net, plan, first, 0, first, town);
            if (square) net.squares.push_back(*square);
        }
        const std::size_t localEnd = net.roads.size();
        for (std::size_t i = first; i < seamEnd; ++i)
            connectStreet(net, plan, i, seamEnd, localEnd, town, true);
        if (!district && (use == District::Suburb || use == District::Upscale)) {
            if (!connectOutlyingStreets(net, plan, cell, first)) {
                net.roads.resize(first);
                net.squares.clear();
                hoods.resize(1);
                out.use = District::Rural;
            }
        } else nodeCrossings(net, false);
    }
    return out;
}

void populatePlots(const Plan& plan, LayoutTile& out) {
    if (out.hoods.size() <= 1) return;
    std::call_once(out.buildings->plotsReady, [&] {
        const auto& land = plan.island();
        const auto& metro = plan.metro();
        const auto* district = metro.tile(out.cell);
        const auto* park = plan.metroPark(out.cell);
        const glm::dvec2 lo = glm::dvec2(out.cell) * kLayoutSize, hi = lo + kLayoutSize;
        const int village = plan.villageAt(out.cell);
        auto plots = buildPlots(land, out.hoods, out.streets, true);
        const auto spans = bridgeReservations(plan, lo, hi);
        std::erase_if(plots, [&](const Plot& p) {
            if (p.hood == 0 || p.square || p.civic || (district && metro.builtCoverage(p.centre) < .25f)) return true;
            if (!plotClearOfHighways(p, plan.roads())) return true;
            if (park && park->coverage(p.centre) > 0.30f) return true;
            for (int i = 0; i < 4; ++i) {
                const glm::dvec2 q = p.corner(i);
                const int owner = hoodAt(land, plan.hoods(), q).hood;
                if (std::any_of(spans.begin(), spans.end(), [&](const auto& span) {
                        return segmentDistance(q, span.a, span.b) <= span.width;
                    })) return true;
                if (q.x < lo.x || q.x >= hi.x || q.y < lo.y || q.y >= hi.y ||
                    (park && park->coverage(q) > 0.46f) ||
                    plan.onAirfield(q, 4) || plan.onHarbour(q, 8) || plan.nearRail(q, 10) || (owner >= 0 && owner != village)) return true;
            }
            return false;
        });
        if (out.use != District::InnerResidential) reserveParking(plots, land, nullptr, &out.streets);
        for (auto& plot : plots)
            if (plot.parking != ParkingUse::None && !parkingClearOfRoads(plot, plan.roads())) plot.parking = ParkingUse::None;
        decltype(out.byCell) byCell;
        for (std::uint32_t i = 0; i < plots.size(); ++i) {
            const auto& p = plots[i].centre;
            byCell[grid::key(grid::cellAt(p.x, p.y))].push_back(i);
        }
        out.byCell = std::move(byCell);
        out.plots = std::move(plots);
    });
}

}              

grid::Zone districtZone(District district) {
    switch (district) {
        case District::Downtown: return grid::Zone::Downtown;
        case District::Midtown: case District::Commercial: return grid::Zone::Office;
        case District::Industrial: case District::Docks: return grid::Zone::Industrial;
        case District::InnerResidential: case District::Upscale: case District::Suburb: return grid::Zone::Residential;
        default: return grid::Zone::Rural;
    }
}

std::shared_ptr<const LayoutTile> LayoutCache::get(const Plan& plan, glm::ivec2 cell, bool plots) const {
    const auto& metro = plan.metro();
    if (!metro.tile(cell) && metro.roadsIn(cell).empty() && settlementDistrict(plan, cell) == District::Rural) return {};
    const std::uint64_t key = grid::pack(cell.x, cell.y);
    Shard& shard = shards_[rng::hash(plan.seed(), cell.x, cell.y) % shards_.size()];
    std::unique_lock lock(shard.mutex);
    if (const auto found = shard.entries.find(key); found != shard.entries.end()) {
        found->second.used = ++shard.clock;
        const auto tile = found->second.tile;
        lock.unlock();
        if (plots) populatePlots(plan, *tile);
        return tile;
    }
    if (shard.entries.size() == 24) {
        const auto old = std::min_element(shard.entries.begin(), shard.entries.end(),
            [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
        shard.entries.erase(old);
    }
    auto tile = std::make_shared<LayoutTile>(buildTile(plan, cell));
    shard.entries.emplace(key, Entry{tile, ++shard.clock});
    lock.unlock();
    if (plots) populatePlots(plan, *tile);
    return tile;
}
}                   
