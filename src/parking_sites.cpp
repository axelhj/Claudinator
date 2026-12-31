#include "parking_sites.hpp"
#include "planning_batch.hpp"
#include "survey.hpp"

#include "railway.hpp"
#include "plan.hpp"
#include "roads.hpp"
#include "rng.hpp"

#include <algorithm>
#include <unordered_map>

namespace town {

glm::dvec2 parkingHalf(const Plot& plot) {
    const double depth = plot.parking == ParkingUse::Garage ? 22.0 : 17.0;
    return glm::min(plot.size * 0.5 - glm::dvec2(0.7, 0.85), glm::dvec2(22.0, depth));
}

std::pair<double, double> parkingHeights(const terrain::Island& land, const Plot& plot) {
    const auto half = parkingHalf(plot);
    double lo = land.ground(plot.centre), hi = lo;
    for (double x : {-half.x, 0.0, half.x})
        for (double z : {-half.y, 0.0, half.y}) {
            const double y = land.ground(plot.centre + plot.right() * x + plot.front * z);
            lo = std::min(lo, y), hi = std::max(hi, y);
        }
    return {lo, hi};
}

namespace {

// The streamed market is surveyed before the through trains. Reserve
// their full spans after grading, before shops or car parks claim lots.
// An elevated deck still needs its piers, and the 9 m road clearance
// cannot accommodate the upper floors. Keep deeply buried spans open.
bool overlapsMarketRail(const Plan& plan,const Plot& p) {
    if (!plan.frame().streaming || p.square) return false;
    constexpr double setback=10.; // Same as district frontages.
    const auto half=p.size*.5;
    const auto right=p.right();
    const auto local=[&](glm::dvec2 q) {
        return glm::dvec2(glm::dot(q-p.centre,right),glm::dot(q-p.centre,p.front));
    };
    const auto crosses=[&](glm::dvec2 a,glm::dvec2 b,double width) {
        auto u=local(a),v=local(b);
        const auto limit=half+width+setback;
        return cropLine(u,v,-limit,limit);
    };
    const auto& net=plan.localRail();
    const auto blocked=[&](grid::CellCoord cell) {
        const auto& rail=plan.railway();
        for (auto i:rail.segmentsIn(cell)) {
            const auto j=rail.next(i);
            if (rail.tunnel[i] && rail.tunnel[j]) continue;
            if (crosses(rail.pts[i],rail.pts[j],kRailHalf)) return true;
        }
        for (int id:net.in(cell)) {
            const auto& line=net.lines[id];
            const auto& r=line.route;
            for (auto i:r.segmentsIn(cell)) {
                const auto j=r.next(i);
                if (crosses(r.pts[i],r.pts[j],4.)) return true;
                if (!line.regional() || (line.mainOffset[i]==0.f && line.mainOffset[j]==0.f)) continue;
                if (crosses(r.pts[i]+r.normalAt(i)*double(line.mainOffset[i]),
                            r.pts[j]+r.normalAt(j)*double(line.mainOffset[j]),4.)) return true;
            }
            const auto [first,end]=line.walks.equal_range(grid::key(cell));
            for (auto it=first;it!=end;++it) {
                const auto& w=net.stations[it->second].walk;
                if (w.road>=0 && crosses(w.from,w.to,6.)) return true;
            }
        }
        return false;
    };
    // Small lots fit the railway index apron even on cell boundaries.
    // Large factory yards may need the neighbouring cell's segments.
    if (glm::length(half+kRailHalf+setback)<=kRailIndexReach)
        return blocked(grid::cellAt(p.centre.x,p.centre.y));
    const auto reach=glm::abs(right)*half.x+glm::abs(p.front)*half.y;
    const auto a=p.centre-reach,b=p.centre+reach;
    const auto lo=grid::cellAt(a.x,a.y),hi=grid::cellAt(b.x,b.y);
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x)
        if (blocked({x,z})) return true;
    return false;
}

bool usable(const terrain::Island& land, const Plot& p) {
    if (p.site!=PublicSite::None || p.park || p.square || p.civic || p.news || p.flex || p.tight || p.size.x < 16.8 || p.size.y < 18.3) return false;
    const auto [low, high] = parkingHeights(land, p);
    const double entry = land.ground(p.centre + p.front * (p.size.y * 0.5 + 2.5));
    return high - low <= (p.parking == ParkingUse::Garage ? 1.75 : 1.15) && std::abs(high - entry) <= .74;
}

}              

bool footprintClearOfRoad(glm::dvec2 centre, glm::dvec2 front, glm::dvec2 half, const Road& road) {
    const glm::dvec2 right(front.y, -front.x);
    const auto local = [&](glm::dvec2 q) {
        const auto d = q - centre;
        return glm::dvec2(glm::dot(d, right), glm::dot(d, front));
    };
    const auto bound = half + road.halfCorridor() + .25;
    for (std::size_t k = 1; k < road.pts.size(); ++k) {
        auto a = local(road.pts[k - 1]), b = local(road.pts[k]);
        if (cropLine(a, b, -bound, bound)) return false;
    }
    if (road.deadEnd && !road.pts.empty()) {
        const auto edge = glm::max(glm::abs(local(road.pts.back())) - half, 0.0);
        if (glm::length(edge) <= road.halfCorridor() + 3.0) return false;
    }
    return true;
}

static bool clearOfRoads(const Plot& p, const RoadNet& net, glm::dvec2 half, bool highwaysOnly) {
    for (std::size_t ri = 0; ri < net.roads.size(); ++ri) {
        const auto& road = net.roads[ri];
        if (highwaysOnly && !road.highwayRoute() && !road.continental && road.town >= 0) continue;
        const double reach = glm::length(half) + road.halfCorridor() + 1.0;
        if (ri < net.bounds.size()) {
            const auto& box = net.bounds[ri];
            if (glm::any(glm::lessThan(p.centre + reach, box.lo)) ||
                glm::any(glm::greaterThan(p.centre - reach, box.hi))) continue;
        }
        for (std::size_t k = 1; k < road.pts.size(); ++k) {
            const auto a = road.pts[k-1], b = road.pts[k];
            if (segmentDistance(p.centre, a, b) > glm::length(half) + road.halfCorridor() + 1) continue;
            const auto local = [&](glm::dvec2 q) { const auto d = q - p.centre;
                return glm::dvec2(glm::dot(d, p.right()), glm::dot(d, p.front)); };
            const auto first = local(a), delta = local(b) - first;
            const auto bound = half + road.halfCorridor() + .25;
            double lo = 0, hi = 1;
            bool overlap = true;
            for (int axis = 0; axis < 2; ++axis) {
                if (std::abs(delta[axis]) < 1e-9) { overlap = overlap && std::abs(first[axis]) <= bound[axis]; continue; }
                const double u = (-bound[axis] - first[axis]) / delta[axis], v = (bound[axis] - first[axis]) / delta[axis];
                lo = std::max(lo, std::min(u,v)); hi = std::min(hi, std::max(u,v));
            }
            if (overlap && lo <= hi) return false;
        }
    }
    return true;
}
bool parkingClearOfRoads(const Plot& p, const RoadNet& net) {
    return clearOfRoads(p, net, parkingHalf(p), false);
}
void removeRoadConflicts(std::vector<Plot>& plots, const Plan& plan,const Survey* survey) {
    struct Batch {
        grid::CellCoord cell{};
        double margin = 0;
        std::vector<std::size_t> indices;
    };
    std::unordered_map<std::uint64_t, std::size_t> cells;
    std::vector<Batch> batches;
    for (std::size_t i = 0; i < plots.size(); ++i) {
        const auto& p = plots[i];
        const auto cell = grid::cellAt(p.centre.x,p.centre.y);
        const auto [it,added]=cells.try_emplace(grid::key(cell),batches.size());
        if (added) batches.emplace_back();
        auto& batch=batches[it->second];
        batch.cell = cell;
        batch.margin = std::max(batch.margin, glm::length(p.size*.5 + kPlotGap) + kHighwayWidth);
        batch.indices.push_back(i);
    }
    // Neighbouring lots share one road query. Workers write independent
    // bytes, then compact the original lots in their seeded order.
    std::vector<std::uint8_t> blocked(plots.size());
    planBatch<24,4>(batches.size(),[&](std::size_t index) {
        if (survey && survey->cancelled()) return;
        const auto& batch=batches[index];
        const auto roads = plan.roadsNear(batch.cell, batch.margin);
        for (const auto i : batch.indices) {
            const auto& p = plots[i];
            blocked[i] = overlapsMarketRail(plan,p) || std::any_of(roads.roads.begin(), roads.roads.end(), [&](const RoadRef& ref) {
                return !footprintClearOfRoad(p.centre, p.front, p.size*.5 + kPlotGap, *ref.road);
            });
        }
    });
    if (survey) survey->check();
    std::size_t count = 0;
    for (std::size_t i = 0; i < plots.size(); ++i)
        if (!blocked[i]) plots[count++] = plots[i];
    plots.resize(count);
}

bool plotClearOfRoads(const Plot& p, const RoadNet& net) {
    const auto half = p.size * .5 + kPlotGap;
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        const auto& road = net.roads[i];
        const double radius = glm::length(half) + road.halfCorridor() + 4.;
        if (i < net.bounds.size() && !net.near(i, p.centre, radius)) continue;
        if (!footprintClearOfRoad(p.centre, p.front, half, road)) return false;
    }
    return true;
}
bool plotClearOfHighways(const Plot& p, const RoadNet& net) {
    return clearOfRoads(p, net, p.size * 0.5, true);
}
void reserveParking(std::vector<Plot>& plots, const terrain::Island& land, const Railway* rail, const RoadNet* roads) {
    std::unordered_map<int, glm::dvec2> squares;
    for (const Plot& p : plots)
        if (p.square) squares.emplace(p.hood, p.centre);
    for (Plot& p : plots) {
        const auto square = squares.find(p.hood);
        const bool nearSquare = square != squares.end() && glm::distance(p.centre, square->second) < 110.0;
        const bool business = p.zone == grid::Zone::Downtown || p.zone == grid::Zone::Office;
        const unsigned chance = business ? 13 : nearSquare ? 28 : p.zone == grid::Zone::Industrial ? 15 : 3;
        if (rng::hash(p.seed, 0xA4721) % 100 < chance && usable(land, p))
            p.parking = ParkingUse::Surface;
    }
    if (rail) for (const auto& stop : rail->stations) {
        const auto p = rail->at(stop.s) + rail->normal(stop.s) * (stop.side * 30.0);
        double nearest = 510.0;
        Plot* chosen = nullptr;
        for (Plot& plot : plots) {
            const double d = glm::distance(p, plot.centre);
            if (d < nearest && plot.parking != ParkingUse::Station && usable(land, plot))
                chosen = &plot, nearest = d;
        }
        if (chosen) chosen->parking = ParkingUse::Station;
    }

    std::unordered_map<std::uint64_t, Plot*> garages;
    for (Plot& p : plots) {
        const bool city = p.zone == grid::Zone::Office || p.zone == grid::Zone::Downtown;
        if ((!city && p.zone != grid::Zone::Industrial) || p.parking == ParkingUse::Station ||
            p.size.x < 24.5 || p.size.y < 31.0) continue;
        Plot garage = p;
        garage.parking = ParkingUse::Garage;
        if (!usable(land, garage) || (roads && !parkingClearOfRoads(garage,*roads))) continue;
        const auto tile = glm::ivec2(glm::floor(p.centre / 1560.0));
        Plot*& chosen = garages[rail ? grid::pack(tile.x, tile.y) : 0];
        if (!chosen || p.size.x * p.size.y > chosen->size.x * chosen->size.y) chosen = &p;
    }
    for (const auto& [key, p] : garages) p->parking = ParkingUse::Garage;
    std::unordered_map<std::uint64_t, Plot*> malls;
    for (auto& p : plots) {
        if (p.zone != grid::Zone::Office || p.size.x < 48. || p.size.y < 42. ||
            p.parking != ParkingUse::None || !usable(land,p)) continue;
        const auto tile = glm::ivec2(glm::floor(p.centre/2100.));
        auto& best = malls[grid::pack(tile.x,tile.y)];
        if (!best || p.size.x*p.size.y > best->size.x*best->size.y) best = &p;
    }
    for (auto& [key, p] : malls) p->site = PublicSite::Mall;
    if (roads) for (auto& plot : plots)
        if (plot.parking != ParkingUse::None && !parkingClearOfRoads(plot, *roads)) plot.parking = ParkingUse::None;
}

}                   
