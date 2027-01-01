#pragma once

#include "parking_sites.hpp"
#include "plan.hpp"
#include "rng.hpp"

#include <algorithm>

namespace town {

// Surveys of fixed sites can request roads and plots before the final
// quarry reservation is known. Country links depend on their neighbours,
// so keep those preliminary cache entries separate from the live ones.
inline std::uint64_t ruralTileKey(const Plan& plan,glm::ivec2 cell) {
    constexpr auto surveyed=std::uint64_t(1)<<62;
    return grid::pack(cell.x,cell.y)^(plan.island().quarries() ? surveyed : 0);
}

template<class Clear>
void villageStreet(const Plan& plan, LayoutTile& tile, RoadView& links, glm::dvec2 centre,
                   double radius, Rng& rng, Clear clear,bool spare) {
    for (const auto& ref : links.roads) {
        const auto& line = ref.road->pts;
        if (ref.road->deadEnd || (line.front() != centre && line.back() != centre)) continue;
        // On a full crossroads, start the village loop one block down a
        // through road. Both ends must land on existing road vertices.
        auto start=centre;
        for (std::size_t i = 1; i < line.size(); ++i) {
            const auto end = line.front() == centre ? line[i] : line[line.size() - i - 1];
            if (!spare && start==centre) {
                if (glm::distance(centre,end)>=65.) start=end;
                continue;
            }
            if (glm::distance(centre, end) < radius * 0.55) continue;
            if (layoutAt(start)!=tile.cell || layoutAt(end)!=tile.cell || glm::distance(centre,end)>radius) break;
            const auto axis = glm::normalize(end - start);
            const auto side = glm::dvec2(-axis.y, axis.x) * (rng.chance(0.5f) ? -1.0 : 1.0);
            for (double offset : {radius * 0.38, -radius * 0.36}) {
                const auto bend = side * offset;
                std::vector<glm::dvec2> path{start, start + bend * 0.74, start + bend + axis * 30.0,
                    glm::mix(start, end, 0.52) + bend * 1.09, end + bend - axis * 30.0, end + bend * 0.74, end};
                if (!clear(path)) continue;
                bool blocked = false;
                for (std::size_t k = 1; k < path.size(); ++k) {
                    const auto a = path[k - 1], b = path[k];
                    const auto touches = [&](const Road& road) {
                        for (std::size_t j = 1; j < road.pts.size(); ++j) {
                            const auto hit = segmentCross(a, b, road.pts[j - 1], road.pts[j]);
                            if (hit && !(k == 1 && hit->x < 0.001) &&
                                !(k + 1 == path.size() && hit->x > 0.999)) return true;
                        }
                        return false;
                    };
                    for (const auto& other : links.roads) blocked |= touches(*other.road);
                    const auto& net = plan.roads();
                    for (std::size_t j = 0; j < net.roads.size(); ++j)
                        if (net.near(j, centre, radius)) blocked |= touches(net.roads[j]);
                }
                if (blocked) continue;
                tile.streets.roads.push_back({RoadKind::Street, 7.0, 1.35, -1, false, std::move(path), 5, -1});
                links.roads.push_back({&tile.streets.roads.front(), rng.next()});
                return;
            }
            break;
        }
    }
}



inline void countryLots(const Plan& plan, LayoutTile& tile, const RoadView& links, glm::dvec2 centre,
                        double radius,const CountryPad* pad=nullptr) {
    const auto cell = tile.cell;
    if (plan.metro().tile(cell) || plan.metro().reserveAt(cell) != ReserveUse::None) return;
    const bool village = radius > 0.0;
    if (links.roads.empty()) return;
    const auto& land = plan.island();
    const auto& net = plan.roads();
    std::vector<const Road*> permanent;
    for (std::size_t i = 0; i < net.roads.size(); ++i)
        if (net.near(i, layoutCentre(cell), kLayoutSize * 0.5 + 65.0)) permanent.push_back(&net.roads[i]);
    const auto fits = [&](const Plot& plot) {
        const auto p = plot.centre;
        if (land.quarryReserved(p,glm::length(plot.size)*.5+5.)) return false;
        if (pad && pad->covers(p,glm::length(plot.size)*.5+2.)) return false;
        if (layoutAt(p) != cell || land.shore(p) < 70.0 || plan.waterReserved(p, 40.0) ||
            plan.nearRail(p, 55.0) || plan.onAirfield(p, 50.0) || plan.onHarbour(p, 50.0) ||
            slopeAt(land, p) > 0.12 || plan.trackDistance(p) < 33.0) return false;
        for (int i = 0; i < 4; ++i) {
            const auto corner = plot.corner(i);
            if (layoutAt(corner) != cell || plan.waterReserved(corner, 15.0) || land.ground(corner) < 2.0) return false;
        }
        for (const auto& other : tile.plots)
            if (glm::distance(p, other.centre) < 0.5 * (glm::length(plot.size) + glm::length(other.size)) + 2.0) return false;
        for (const auto& hood : plan.hoods())
            if (glm::distance(p, hood.centre) < hood.reach * 1.4 + 135.0) return false;
        for (const auto& ref : links.roads)
            if (!footprintClearOfRoad(p, plot.front, plot.size * 0.5 + kPlotGap, *ref.road)) return false;
        for (const auto* road : permanent)
            if (!footprintClearOfRoad(p, plot.front, plot.size * 0.5 + 6.0, *road)) return false;
        return true;
    };
    Neighbourhood hood;
    hood.centre = centre;
    hood.village = village;
    if (village) hood.reach = radius;
    hood.density = 1.19f;
    hood.suburb = true;
    tile.hoods.push_back(hood);
    const auto add = [&](Plot plot) {
        if (!fits(plot)) return;
        const auto at = grid::cellAt(plot.centre.x, plot.centre.y);
        tile.byCell[grid::key(at)].push_back(std::uint32_t(tile.plots.size()));
        tile.plots.push_back(plot);
    };
    for (const auto& ref : links.roads) {
        const auto& road = *ref.road;
        const auto& line = road.pts;
        Rng rng(rng::hash(ref.seedId, 0xCAB1));
        if (village) {
            if (road.deadEnd || (road.kind!=RoadKind::Street && line.front()!=centre && line.back()!=centre)) continue;


            const bool reverse = line.back() == centre;
            for (std::size_t i = 1; i < line.size(); ++i) {
                const auto a = reverse ? line[line.size() - i] : line[i - 1];
                const auto b = reverse ? line[line.size() - 1 - i] : line[i];
                if (glm::distance(a, centre) > radius) break;
                const double length = glm::distance(a, b);
                if (length < 26.0) continue;
                const auto d = (b - a) / length;
                for (const double sign : {-1.0, 1.0}) {
                    const auto front = sign * glm::dvec2(-d.y, d.x);
                    const double pitch = rng.uniform(40.0f, 50.0f);
                    for (double t = rng.uniform(15.0f, 25.0f); t < length - 10.0; t += pitch) {
                        const auto gate = a + d * t;
                        if (glm::distance(gate, centre) > radius || rng.chance(0.09f)) continue;
                        const double depth = rng.uniform(23, 31);
                        const auto p = gate - front * (depth * 0.5 + road.halfCorridor() + 2.8);
                        Plot lot{p, front, {rng.uniform(21, 28), depth}, 0, grid::Zone::Residential, rng.next()};
                        lot.verge = 2.8f;
                        if (radius > 300.0 && glm::distance(gate, centre) < 190.0 && rng.chance(0.15f))
                            lot.zone = grid::Zone::Office;
                        add(lot);
                    }
                }
            }
            continue;
        }
        if (road.deadEnd) {
            if (!rng.chance(0.58f)) continue;
            const auto front = glm::normalize(line[line.size() - 2] - line.back());
            Plot cabin{line.back() - front * 20.0, front, {21.0, 25.0}, 0, grid::Zone::Residential, rng.next()};
            cabin.verge = 7.5f;
            add(cabin);
            continue;
        }
        if (!rng.chance(road.dirt ? 0.17f : 0.43f)) continue;
        const double centre = rng.uniform(0.18f, 0.82f);
        const double spread = rng.uniform(0.065f, 0.23f);
        for (std::size_t i = 1; i < line.size(); ++i) {
            const auto a = line[i - 1], b = line[i];
            if (std::abs((i - 0.5) / (line.size() - 1) - centre) > spread || glm::distance(a, b) < 42.0) continue;
            const auto dir = glm::normalize(b - a);
            for (const double sign : {-1.0, 1.0}) {
                if (!rng.chance(0.76f)) continue;
                const auto front = sign * glm::dvec2(-dir.y, dir.x);
                const auto gate = glm::mix(a, b, double(rng.uniform(0.41f, 0.59f)));
                const double depth = rng.uniform(27.0f, 39.0f);
                const auto p = gate - front * (depth * 0.5 + road.halfCorridor() + 2.4);
                Plot lot{p, front, {rng.uniform(23, 35), depth}, 0, grid::Zone::Residential, rng.next()};
                lot.verge = 2.4f;
                add(lot);
            }
        }
    }
}

inline void countryHomes(const Plan& plan, LayoutTile& tile) {
    if (auto village = plan.countryVillage(tile.cell)) {
        tile.plots = village->plots;
        tile.hoods = village->hoods;
        tile.byCell = village->byCell;
        return;
    }
    const auto lo = glm::dvec2(tile.cell) * kLayoutSize;
    const auto links = plan.countryRoads(lo - 36.0, lo + kLayoutSize + 36.0);
    countryLots(plan, tile, links, layoutCentre(tile.cell), 0.0);
}

}
