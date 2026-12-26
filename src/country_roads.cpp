#include "country_roads.hpp"

#include "noise.hpp"
#include "plan.hpp"
#include "rng.hpp"
#include "route.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace town {
namespace {
using Point = glm::dvec2;

bool inBox(Point p, Point lo, Point hi) {
    return p.x >= lo.x && p.y >= lo.y && p.x < hi.x && p.y < hi.y;
}

// Filter large regional lists once per routing window, outside the terrain sampler.
struct Corridor {
    const Plan& plan;
    Point lo, hi;
    std::vector<const Airfield*> strips;
    std::vector<const Harbour*> ports;
    std::vector<const Neighbourhood*> hoods;
    std::vector<std::pair<Point, Point>> highways;
    std::vector<Point> farms;

    Corridor(const Plan& world, Point a, Point b) : plan(world), lo(a), hi(b) {
        for (const auto& field : plan.airfields())
            if (inBox(field.centre, lo - field.length, hi + field.length)) strips.push_back(&field);
        for (const auto& port : plan.harbours())
            if (inBox(port.shore, lo - 1500.0, hi + 1500.0)) ports.push_back(&port);
        for (const auto& hood : plan.hoods())
            if (inBox(hood.centre, lo - 2000.0, hi + 2000.0)) hoods.push_back(&hood);
        const auto& net = plan.roads();
        for (std::size_t i = 0; i < net.roads.size(); ++i) {
            const auto& road = net.roads[i];
            if (road.kind != RoadKind::Highway || !net.near(i, (lo + hi) * 0.5, kLayoutSize + 50.0)) continue;
            for (std::size_t j = 1; j < road.pts.size(); ++j) {
                const auto p = road.pts[j - 1], q = road.pts[j];
                if (glm::any(glm::greaterThan(glm::min(p, q), hi + 45.0)) ||
                    glm::any(glm::lessThan(glm::max(p, q), lo - 45.0))) continue;
                highways.emplace_back(p, q);
            }
        }
        for (const auto& track : plan.tracks())
            if (!track.pts.empty() && inBox(track.pts.front(), lo - 100.0, hi + 100.0)) farms.push_back(track.pts.front());
        const auto first = layoutAt(lo), last = layoutAt(hi - 0.1);
        for (int z = first.y; z <= last.y; ++z)
            for (int x = first.x; x <= last.x; ++x)
                if (settlementDistrict(plan, {x, z}) == District::Farmstead)
                    farms.push_back(plan.farmAt(layoutCentre({x, z})).site);
    }

    bool blocked(Point p) const {
        if (!inBox(p, lo, hi) || plan.waterReserved(p, 18.0) || plan.nearRail(p, 24.0)) return true;
        for (const auto* field : strips) if (field->covers(p, 40.0)) return true;
        for (const auto* port : ports) if (port->covers(p, 30.0)) return true;
        for (const auto* hood : hoods) if (glm::distance(p, hood->centre) < hood->reach * 1.28 + 80.0) return true;
        for (const auto& [a, b] : highways) if (segmentDistance(p, a, b) < 26.0) return true;
        for (const auto site : farms) if (glm::distance(p, site) < 65.0) return true;
        return false;
    }

    bool clear(const std::vector<Point>& points) const {
        if (points.size() < 2 || blocked(points.front())) return false;
        double previous = plan.island().ground(points.front());
        if (previous < 1.0) return false;
        for (std::size_t i = 1; i < points.size(); ++i) {
            const auto a = points[i - 1], b = points[i];
            const double length = glm::distance(a, b);
            if (length < 0.5) return false;
            const int count = int(std::ceil(length / 24.0));
            for (int j = 1; j <= count; ++j) {
                const auto p = glm::mix(a, b, double(j) / count);
                if (blocked(p)) return false;
                const double height = plan.island().ground(p);
                if (height < 1.0 || std::abs(height - previous) > 0.165 * length / count) return false;
                previous = height;
            }
        }
        return true;
    }

    std::vector<Point> connect(Point a, Point b, Rng& rng, bool pass) const {
        const double length = glm::distance(a, b);
        const auto dir = (b - a) / length;
        const Point side(-dir.y, dir.x);
        const double sway = rng.uniform(-0.15f, 0.15f) * length;
        const double phase = rng.uniform(-3.14f, 3.14f);
        const int steps = std::max(6, int(std::ceil(length / 85.0)));
        std::vector<Point> road{a};
        for (int i = 1; i < steps; ++i) {
            const double t = double(i) / steps;
            const double bend = sway + std::min(57.0, length * 0.04) * std::sin(10.0 * t + phase);
            road.push_back(glm::mix(a, b, t) + side * (std::sin(std::numbers::pi * t) * bend));
        }
        road.push_back(b);
        if (clear(road)) return road;

        // Search for a saddle or valley and round the turns. Recheck the
        // final alignment against actual ground, including relief and river cuts.
        const auto cost = [&](Point p) { return blocked(p) ? 10000.0 : 0.0; };
        road = routeOverLand(plan.island(), a, b, cost, 0.14, {39.0, 235.0}, pass ? 900.0 : 480.0);
        if (clear(road)) return road;
        return {};
    }
};
}

CountryRoads::Junction CountryRoads::survey(const Plan& plan, glm::ivec2 cell) const {
    const auto centre = layoutCentre(cell);
    const auto& land = plan.island();
    if (!plan.bounds().contains(grid::cellAt(centre.x, centre.y)) || plan.metro().tile(cell) ||
        !plan.metro().roadsIn(cell).empty() || plan.villageAt(cell) >= 0 || land.shore(centre) < -1250.0) return {};
    Rng rng(rng::hash(plan.seed(), 0xC011, cell.x, cell.y));
    const auto wish = centre + Point{rng.uniform(-560, 560), rng.uniform(-560, 560)};
    const auto& net = plan.roads();
    const auto lo = Point(cell) * kLayoutSize;
    const Corridor clear(plan, lo, lo + kLayoutSize);
    Point access{};
    double best = 1650.0;
    std::size_t index = net.roads.size();
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        if (!net.near(i, centre, kLayoutSize * 0.5)) continue;
        const auto& road = net.roads[i];
        if (road.hood >= 0 || road.kind == RoadKind::Highway || !plan.roadHasAccess(i)) continue;
        for (const auto p : road.pts) {
            const double d = glm::distance(p, wish);
            if (d >= best || clear.blocked(p) || plan.waterReserved(p, 65.0) || land.shore(p) < 40.0) continue;
            best = d;
            access = p;
            index = i;
        }
    }
    const bool existing = index < net.roads.size();
    Point at = access;
    if (!existing || best > 390.0) {
        double lowest = 1e9;
        for (int i = 0; i < 6; ++i) {
            const auto p = i == 0 ? wish : centre + Point{rng.uniform(-810, 810), rng.uniform(-810, 810)};
            if (land.shore(p) < 45.0 || plan.waterReserved(p, 35.0) || clear.blocked(p)) continue;
            const double score = land.ground(p) + 360.0 * slopeAt(land, p) + 0.025 * glm::distance(p, wish);
            if (score < lowest) lowest = score, at = p;
        }
        if (!existing && lowest == 1e9) return {};
        if (existing && glm::distance(at, access) < 220.0) at = access;
    }
    const double height = land.ground(at);
    const bool mountains = height > 145.0 || slopeAt(land, at) > 0.075;
    bool settled = existing || settlementDistrict(plan, cell) != District::Rural ||
                   plan.metro().reserveAt(cell) == ReserveUse::Fields;
    if (!settled)
        for (const auto& town : plan.towns())
            if (glm::distance(at, town.centre) < (town.city ? 14000.0 : 5200.0)) { settled = true; break; }
    const bool lakeside = plan.lake() && inBox(at, plan.lake()->lo - 3000.0, plan.lake()->hi + 3000.0);
    const double activity = noise::fbm(rng::hash(plan.seed(), 0xC012), at / 16400.0, 3);
    const double density = settled || lakeside ? 0.98 : mountains ? 0.67 + activity : 0.87 + activity;
    if (!settled && !lakeside && activity < -0.29) return {};
    return {at, std::clamp(density, 0.25, 0.99), existing, mountains, settled || lakeside, access, index};
}

std::shared_ptr<CountryRoads::Survey> CountryRoads::get(const Plan& plan, glm::ivec2 cell) const {
    const auto id = grid::pack(cell.x, cell.y);
    auto& cache = caches_[rng::hash(plan.seed(), cell.x, cell.y) % caches_.size()];
    std::shared_ptr<Survey> tile;
    {
        std::lock_guard lock(cache.mutex);
        auto& entry = cache.tiles[id];
        if (!entry) entry = std::make_shared<Survey>();
        tile = entry;
        tile->used = ++cache.clock;
        if (cache.tiles.size() > 128) {
            const auto oldest = std::min_element(cache.tiles.begin(), cache.tiles.end(),
                [](const auto& a, const auto& b) { return a.second->used < b.second->used; });
            cache.tiles.erase(oldest);
        }
    }
    std::call_once(tile->surveyed, [&] { tile->junction = survey(plan, cell); });
    return tile;
}

void CountryRoads::route(const Plan& plan, glm::ivec2 cell, Survey& tile) const {
    const auto a = tile.junction;
    if (a.density <= 0.0) return;
    auto& routes = tile.routes.roads;
    const auto lo = Point(cell) * kLayoutSize;
    if (a.existing && a.at != a.access) {
        Rng rng(rng::hash(plan.seed(), 0xC016, cell.x, cell.y));
        const Corridor corridor(plan, lo, lo + kLayoutSize);
        auto link = corridor.connect(a.access, a.at, rng, a.mountain);
        if (!link.empty()) routes.push_back({RoadKind::Collector, 6.8, 0.0, -1, false, std::move(link), 3, -1});
    }
    for (const auto delta : {glm::ivec2(1, 0), glm::ivec2(0, 1)}) {
        const auto b = get(plan, cell + delta)->junction;
        if (b.density <= 0.0 || glm::distance(a.at, b.at) < 120.0) continue;
        if (a.existing && b.existing && a.road == b.road && a.at == a.access && b.at == b.access) continue;
        Rng rng(rng::hash(plan.seed(), 0xC013, cell.x, cell.y, delta.x));
        if (rng.uniform() > (a.density + b.density) * 0.5) continue;
        const Corridor corridor(plan, lo, lo + (Point(delta) + 1.0) * kLayoutSize);
        const bool pass = a.mountain || b.mountain;
        auto path = corridor.connect(a.at, b.at, rng, pass);
        if (path.empty()) continue;
        const bool gravel = rng.chance(a.settled || b.settled ? 0.29f : pass ? 0.56f : 0.44f);
        routes.push_back({RoadKind::Collector, gravel ? 5.6 : 7.2, 0.0, -1, false, std::move(path), delta.x, -1});
        routes.back().dirt = gravel;
    }
    if (routes.empty() && !a.existing) return;
    Rng rng(rng::hash(plan.seed(), 0xC014, cell.x, cell.y));
    if (!rng.chance(a.settled ? 0.40f : 0.26f)) return;
    const bool accessSpur = routes.empty();
    const auto& main = accessSpur ? plan.roads().roads[a.road].pts : routes.front().pts;
    const auto start = accessSpur ? a.access : main[main.size() / 3];
    const auto axis = main.back() - main.front();
    if (glm::length(axis) < 1.0) return;
    const auto dir = glm::normalize(axis);
    const Corridor corridor(plan, lo, lo + kLayoutSize);
    if (!inBox(start, lo, lo + kLayoutSize)) return;
    // Prefer a view of the water or a local high point, with a turning bulb.
    Point end = start;
    double best = -1e9;
    for (int j = 0; j < 8; ++j) {
        const auto lateral = (j % 2 ? 1.0 : -1.0) * rng.uniform(270, 910);
        const auto p = start + Point(-dir.y, dir.x) * lateral + dir * double(rng.uniform(-180, 180));
        if (corridor.blocked(p) || plan.island().shore(p) < 42.0) continue;
        const double score = plan.island().ground(p) + (plan.waterReserved(p, 220.0) ? 210.0 : 0.0) -
                             slopeAt(plan.island(), p) * 260.0;
        if (score > best) best = score, end = p;
    }
    if (end == start) return;
    auto spur = corridor.connect(start, end, rng, false);
    if (spur.empty()) return;
    routes.push_back({RoadKind::Collector, 3.9, 0.0, -1, true, std::move(spur), 2, -1});
    routes.back().dirt = true;
}

// Do not publish a handful of disconnected segments on a hillside. A
// regional network may extend far beyond the active window. Stop the search
// at a permanent junction or a component spanning six districts.
bool CountryRoads::connected(const Plan& plan, glm::ivec2 cell) const {
    std::vector<glm::ivec2> queue{cell};
    for (std::size_t n = 0; n < queue.size(); ++n) {
        const auto here = queue[n];
        const auto current = get(plan, here);
        const auto& junction = current->junction;
        if (junction.existing && junction.at == junction.access) return true;
        for (const auto offset : {glm::ivec2(0, 0), {-1, 0}, {0, -1}}) {
            const auto owner = here + offset;
            const auto tile = get(plan, owner);
            std::call_once(tile->routed, [&] { route(plan, owner, *tile); });
            for (const auto& road : tile->routes.roads) {
                if (road.deadEnd) continue;
                const auto a = road.pts.front(), b = road.pts.back();
                if (a != junction.at && b != junction.at) continue;
                const auto other = a == junction.at ? b : a;
                if (junction.existing && other == junction.access) return true;
                const auto next = layoutAt(other);
                if (std::find(queue.begin(), queue.end(), next) != queue.end()) continue;
                queue.push_back(next);
                if (queue.size() >= 6) return true;
            }
        }
    }
    return false;
}

void CountryRoads::append(const Plan& plan, RoadView& view, Point lo, Point hi) const {
    if (plan.showcase() != Showcase::None) return;
    const auto first = layoutAt(lo) - 1, last = layoutAt(hi);
    for (int z = first.y; z <= last.y; ++z)
        for (int x = first.x; x <= last.x; ++x) {
            const auto tile = get(plan, {x, z});
            std::call_once(tile->routed, [&] { route(plan, {x, z}, *tile); });
            if (tile->routes.roads.empty()) continue;
            std::call_once(tile->checked, [&] { tile->connected = connected(plan, {x, z}); });
            const auto before = view.roads.size();
            for (std::size_t i = 0; i < tile->routes.roads.size(); ++i) {
                const auto& road = tile->routes.roads[i];
                if (!tile->connected && !(road.deadEnd && tile->junction.existing &&
                    road.pts.front() == tile->junction.access)) continue;
                for (std::size_t j = 1; j < road.pts.size(); ++j) {
                    const auto a = road.pts[j - 1], b = road.pts[j];
                    if (glm::any(glm::lessThan(glm::max(a, b), lo)) ||
                        glm::any(glm::greaterThan(glm::min(a, b), hi))) continue;
                    view.roads.push_back({&road, rng::hash(plan.seed(), 0xC015, x, z, i)});
                    break;
                }
            }
            if (view.roads.size() != before) view.tiles.emplace_back(tile, &tile->routes);
        }
}
}
