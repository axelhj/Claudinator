#include "plan.hpp"

#include <algorithm>
#include <array>

namespace town {

Plan::Plan(std::uint64_t seed) : Plan(RegionFrame{.worldSeed = seed, .terrainSeed = seed}) {}

Plan::Plan(const RegionFrame& frame)
    : frame_(frame),
      island_(frame.terrainSeed, frame.bounds, frame.population >= 3000000 ? 48000.0 : terrain::kMainlandRadius),
      hoods_(placeNeighbourhoods(island_)),
      towns_(placeTowns(island_, hoods_, frame.population)),
      metro_(frame.home() ? MetroLayout{} : buildMetros(island_, towns_, frame.bounds)),
      airfields_(placeAirfields(island_, hoods_, towns_)),
      roads_(buildRoads(island_, hoods_, towns_, airfields_)),
      rail_(buildRailway(island_, hoods_, towns_, airfields_, roads_)),
      plots_(buildPlots(island_, hoods_, roads_)),
      tracks_(buildTracks(island_, hoods_, roads_)) {
    island_.carve(railCut(rail_));
    std::erase_if(plots_, [&](const Plot& p) {  // none under the railway
        for (int k = 0; k < 4; ++k)
            if (nearRail(p.corner(k), 8.0)) return true;
        return nearRail(p.centre, 8.0);
    });
    station_ = placeStation(island_, plots_);
    if (station_) plots_[std::size_t(station_->plot)].news = true;
    for (std::uint32_t i = 0; i < plots_.size(); ++i)
        plotIndex_[grid::key(grid::cellAt(plots_[i].centre.x, plots_[i].centre.y))].push_back(i);
    std::erase_if(tracks_, [&](const Track& t) {  // a farm cut by an airfield has no farmstead
        return std::any_of(t.pts.begin(), t.pts.end(), [&](glm::dvec2 p) { return onAirfield(p, 40.0) || nearRail(p, 25.0); });
    });
    for (const Track& t : tracks_) farmsteads_.insert(grid::pack(t.farmI, t.farmJ));
}

const std::vector<std::uint32_t>& Plan::plotsIn(grid::CellCoord c) const {
    static const std::vector<std::uint32_t> kNone;
    const auto it = plotIndex_.find(grid::key(c));
    return it == plotIndex_.end() ? kNone : it->second;
}

grid::Zone Plan::zoneAt(glm::dvec2 p) const {
    const Region r = hoodAt(island_, hoods_, p);
    if (r.hood < 0) return grid::Zone::Rural;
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
