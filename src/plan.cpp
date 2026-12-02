#include "plan.hpp"
#include "parking_sites.hpp"

#include "rng.hpp"

#include <algorithm>
#include <array>

namespace town {

Plan::Plan(std::uint64_t seed) : Plan(RegionFrame{.worldSeed = seed, .terrainSeed = seed}) {}

Plan::Plan(const RegionFrame& frame)
    : frame_(frame),
      island_(frame.terrainSeed, frame.coreBounds(), frame.population >= 3000000 ? 48000.0 : terrain::kMainlandRadius),
      hoods_(placeNeighbourhoods(island_)),
      towns_(placeTowns(island_, hoods_, frame.population)),
      airfields_(placeAirfields(island_, hoods_, towns_)),
      metro_(frame.home() ? MetroLayout{} : buildMetros(island_, towns_, frame.bounds, airfields_)),
      harbours_(placeHarbours(island_, frame.bounds, hoods_, airfields_, towns_, metro_)),
      roads_(buildRoads(island_, hoods_, towns_, airfields_, &harbours_)),
      rail_(buildRailway(island_, hoods_, towns_, airfields_, roads_)),
      plots_(buildPlots(island_, hoods_, roads_)),
      tracks_(buildTracks(island_, hoods_, roads_)) {
    island_.carve(railCut(rail_));
    std::erase_if(plots_, [&](const Plot& p) {  // none under the railway
        for (int k = 0; k < 4; ++k)
            if (nearRail(p.corner(k), 8.0)) return true;
        return nearRail(p.centre, 8.0) || onHarbour(p.centre, 20.0);
    });
    station_ = placeStation(island_, plots_);
    if (station_) plots_[std::size_t(station_->plot)].news = true;
    reserveParking(plots_, island_, &rail_);
    for (std::uint32_t i = 0; i < plots_.size(); ++i)
        plotIndex_[grid::key(grid::cellAt(plots_[i].centre.x, plots_[i].centre.y))].push_back(i);
    std::erase_if(tracks_, [&](const Track& t) {  // a farm cut by an airfield has no farmstead
        return std::any_of(t.pts.begin(), t.pts.end(), [&](glm::dvec2 p) { return onAirfield(p, 40.0) || onHarbour(p, 30.0) || nearRail(p, 25.0); });
    });
    for (const Track& t : tracks_) farmsteads_.insert(grid::pack(t.farmI, t.farmJ));
}

const std::vector<std::uint32_t>& Plan::plotsIn(grid::CellCoord c) const {
    static const std::vector<std::uint32_t> kNone;
    const auto it = plotIndex_.find(grid::key(c));
    return it == plotIndex_.end() ? kNone : it->second;
}

PlotView Plan::plotsAt(grid::CellCoord cell) const {
    PlotView view;
    for (const std::uint32_t i : plotsIn(cell)) view.plots.push_back({&plots_[i], &hoods_[std::size_t(plots_[i].hood)], int(i)});
    view.tile = layout(layoutAt(grid::cellOrigin(cell) + grid::kCellSize * 0.5));
    if (view.tile) {
        const auto it = view.tile->byCell.find(grid::key(cell));
        if (it != view.tile->byCell.end())
            for (const auto i : it->second) {
                const Plot& plot = view.tile->plots[i];
                view.plots.push_back({&plot, &view.tile->hoods[std::size_t(plot.hood)], -int(i) - 2});
            }
    }
    return view;
}

RoadView Plan::roadsNear(glm::dvec2 lo, glm::dvec2 hi) const {
    RoadView view;
    const auto intersects = [&](const Road& road) {
        for (std::size_t i = 1; i < road.pts.size(); ++i) {
            const glm::dvec2 a = glm::min(road.pts[i - 1], road.pts[i]), b = glm::max(road.pts[i - 1], road.pts[i]);
            if (b.x >= lo.x && a.x <= hi.x && b.y >= lo.y && a.y <= hi.y) return true;
        }
        return false;
    };
    for (std::size_t i = 0; i < roads_.roads.size(); ++i) {
        if (i < roads_.bounds.size()) {
            const auto& box = roads_.bounds[i];
            if (box.lo.x > hi.x || box.hi.x < lo.x || box.lo.y > hi.y || box.hi.y < lo.y) continue;
        }
        if (intersects(roads_.roads[i])) view.roads.push_back({&roads_.roads[i], i});
    }
    if (metro_.metros().empty()) return view;
    const auto min = layoutAt(lo), max = layoutAt(hi);
    for (int z = min.y; z <= max.y; ++z)
        for (int x = min.x; x <= max.x; ++x) {
            auto tile = layout({x, z});
            if (!tile) continue;
            for (std::size_t i = 0; i < tile->roads.size(); ++i)
                if (intersects(tile->roads[i]))
                    view.roads.push_back({&tile->roads[i], rng::hash(seed(), 0x70AD, x, z, i)});
            view.tiles.push_back(std::move(tile));
        }
    return view;
}

grid::Zone Plan::zoneAt(glm::dvec2 p) const {
    const Region r = hoodAt(island_, hoods_, p);
    if (r.hood < 0) return districtZone(metro_.district(p));
    const Neighbourhood& h = hoods_[std::size_t(r.hood)];
    return h.inCentre(p, kCentreFringe) ? grid::Zone::Downtown : h.zone;
}

std::vector<std::uint8_t> debugMap(const Plan& plan, int size, double half) {
    if (half <= 0.0) half = plan.bounds().mapHalf();
    std::vector<std::uint8_t> rgb = terrain::debugMap(plan.island(), size, true, half);
    const double texel = 2.0 * half / size;
    const auto at = [&](int x, int y) {
        return glm::dvec2(-half + (x + 0.5) * texel,
                          -half + (y + 0.5) * texel);
    };
    constexpr std::array<glm::dvec3, 5> kZone{{{0.85, 0.25, 0.25},   // Downtown
                                               {0.95, 0.6, 0.2},     // Office
                                               {0.95, 0.9, 0.35},    // Residential
                                               {0.55, 0.45, 0.75},   // Industrial
                                               {0.0, 0.0, 0.0}}};
    const auto blend = [&](int x, int y, glm::dvec3 c, double a) {
        for (int k = 0; k < 3; ++k) {
            std::uint8_t& v = rgb[(std::size_t(y) * size + x) * 3 + k];
            v = std::uint8_t(std::clamp(glm::mix(v / 255.0, c[k], a), 0.0, 1.0) * 255.0 + 0.5);
        }
    };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const glm::dvec2 p = at(x, y);
            if (plan.island().shore(p) < 0.0) continue;
            const Region r = hoodAt(plan.island(), plan.hoods(), p);
            if (r.green) blend(x, y, {0.1, 0.3, 0.1}, 0.35);
            else if (r.hood >= 0) blend(x, y, kZone[std::size_t(plan.hoods()[std::size_t(r.hood)].zone)], 0.45);
        }
    for (const Segment& s : segments(plan.roads())) {
        const double len = glm::length(s.b - s.a);
        const bool street = s.kind == RoadKind::Street || s.kind == RoadKind::Collector;
        const bool highway = s.kind == RoadKind::Highway;
        const double r = street ? 0.0 : highway ? 1.6 : 0.8;
        const glm::dvec3 c = street ? glm::dvec3(0.25) : highway ? glm::dvec3(0.75, 0.4, 0.05) : glm::dvec3(0.08);
        for (double t = 0.0; t <= len; t += texel * 0.5) {
            const glm::dvec2 q = (s.a + (s.b - s.a) * (t / len) + half) / texel;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const glm::ivec2 k(glm::floor(q + glm::dvec2(dx, dy) * r));
                    if (k.x >= 0 && k.y >= 0 && k.x < size && k.y < size) blend(k.x, k.y, c, 0.9);
                }
        }
    }
    const Railway& rail = plan.railway();  // blue, bridges magenta, tunnels grey; stations white
    for (std::size_t i = 0; i < rail.pts.size(); ++i) {
        const glm::dvec2 a = rail.pts[i], b = rail.pts[rail.next(i)];
        const glm::dvec3 c = rail.tunnel[i] ? glm::dvec3(0.6) : rail.bridge[i] ? glm::dvec3(0.9, 0.1, 0.8) : glm::dvec3(0.1, 0.2, 0.75);
        for (double t = 0.0; t <= 1.0; t += texel * 0.5 / rail.step)
            for (int d = -1; d <= 1; ++d) {
                const glm::ivec2 k(glm::floor((glm::mix(a, b, t) + half) / texel) + glm::dvec2(d, -d));
                if (k.x >= 0 && k.y >= 0 && k.x < size && k.y < size) blend(k.x, k.y, c, 0.95);
            }
    }
    for (const RailStation& st : rail.stations) {
        const glm::ivec2 c((rail.at(st.s) + half) / texel);
        for (int dy = -4; dy <= 4; ++dy)
            for (int dx = -4; dx <= 4; ++dx)
                if (c.x + dx >= 0 && c.y + dy >= 0 && c.x + dx < size && c.y + dy < size) blend(c.x + dx, c.y + dy, {1.0, 1.0, 1.0}, 1.0);
    }
    for (const Track& t : plan.tracks())
        for (std::size_t i = 1; i < t.pts.size(); ++i) {
            const double len = glm::length(t.pts[i] - t.pts[i - 1]);
            for (double s = 0.0; s <= len; s += texel * 0.5) {
                const glm::ivec2 k(glm::floor((t.pts[i - 1] + (t.pts[i] - t.pts[i - 1]) * (s / len) + half) / texel));
                if (k.x >= 0 && k.y >= 0 && k.x < size && k.y < size) blend(k.x, k.y, {0.45, 0.32, 0.18}, 0.9);
            }
        }
    for (const Neighbourhood& h : plan.hoods()) {
        const glm::ivec2 c((h.centre + half) / texel);
        for (int dy = -3; dy <= 3; ++dy)
            for (int dx = -3; dx <= 3; ++dx) {
                const glm::ivec2 q = c + glm::ivec2(dx, dy);
                if (q.x >= 0 && q.y >= 0 && q.x < size && q.y < size) blend(q.x, q.y, {0, 0, 0}, 1.0);
            }
    }
    return rgb;
}

}  // namespace town
