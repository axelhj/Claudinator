#include "country_roads.hpp"

#include "country_homes.hpp"
#include "district_junctions.hpp"
#include "mountain_grade.hpp"
#include "noise.hpp"
#include "plan.hpp"
#include "rng.hpp"
#include "route.hpp"
#include "rural_surface.hpp"
#include "terrain_outer.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace town {
namespace {
using Point = glm::dvec2;

bool inBox(Point p, Point lo, Point hi) {
    return p.x >= lo.x && p.y >= lo.y && p.x < hi.x && p.y < hi.y;
}


// Choose the fraction devoted to linked turns independently from their
// sharpness. One survey covers roughly 1-2 km. Within it, change the length,
// spacing, handedness and radius of each bend. The polynomial and its first
// two derivatives vanish at both ends, including at a change of survey.
struct Bend {
    double start, span, offset;
    double at(double distance) const {
        const double t=glm::clamp((distance-start)/span,0.,1.);
        const double q=4.*t*(1.-t);
        return offset*q*q*q;
    }
};

std::vector<Bend> bends(double length,Rng rng) {
    std::vector<Bend> result;
    double sign=rng.chance(.5f) ? 1. : -1.;
    const int regions=std::max(1,int(std::round(length/1700.)));
    const double region=length/regions;
    for (int section=0;section<regions;++section) {
        const double fraction=rng.uniform(.42f,.99f);
        const double radius=glm::mix(82.,246.,double(rng.uniform()));
        const double typical=glm::clamp(2.6*radius,235.,485.);
        const int count=std::max(1,int(std::round(region*fraction/typical)));
        double remaining=region*fraction, gap=region-remaining;
        double pos=section*region;
        for (int i=count;i>0;--i) {
            const double space=gap/(i+1)*rng.uniform(.35f,1.65f);
            pos+=space;
            gap-=space;
            const double span=remaining/i*(i==1 ? 1. : rng.uniform(.73f,1.28f));
            remaining-=span;
            // At the apex curvature is 24*offset/span^2. Limit the
            // approach angle too, even on a particularly long bend.
            const double r=std::max(72.,radius*rng.uniform(.64f,1.29f));
            const double amplitude=std::min(.164*span,span*span/(24.*r));
            result.push_back({pos,span,sign*amplitude});
            pos+=span;
            if (rng.chance(.74f)) sign=-sign;
        }
    }
    return result;
}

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
            if (!road.slip && road.kind != RoadKind::Highway && !(road.continental && mountainRoad(road))) continue;
            if (!net.near(i, (lo + hi) * 0.5, kLayoutSize + 50.0)) continue;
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
            const int count = int(std::ceil(length / 13.0));
            for (int j = 1; j <= count; ++j) {
                const auto p = glm::mix(a, b, double(j) / count);
                if (blocked(p)) return false;
                const double height = plan.island().ground(p);
                if (height < 1.0 || std::abs(height - previous) > 0.14 * length / count) return false;
                previous = height;
            }
        }
        return true;
    }

    std::vector<Point> connect(Point a, Point b, Rng& rng, bool pass) const {
        const double length = glm::distance(a, b);
        const auto dir = (b - a) / length;
        const Point side(-dir.y, dir.x);
        // Mix broad valley sweeps with shorter linked turns. Fade the
        // offset at both junctions so nearby exits do not fold together.
        const double sway = rng.uniform(-.10f,.10f)*length;
        const double phase = rng.uniform(-3.14f,3.14f);
        const auto turns=bends(length,rng);
        const int steps=std::max(9,int(std::ceil(length/12.)));
        std::vector<Point> road;
        for (const double sideScale : {1.,-.82,.48}) {
            road={a};
            std::size_t next=0;
            for (int i=1;i<steps;++i) {
                const double t=double(i)/steps;
                const double envelope=std::sin(std::numbers::pi*t);
                const double at=t*length;
                while (next+1<turns.size() && at>turns[next].start+turns[next].span) ++next;
                const double bend=.66*sway*envelope*envelope+turns[next].at(at);
                road.push_back(glm::mix(a,b,t)+side*(sideScale*bend));
            }
            road.push_back(b);
            if (clear(road)) return road;
        }
        // A wide arc may run into a ridge or leave the corridor. Try
        // narrow linked S bends on either side before giving up the link.
        const double wave=std::min(length,560.+160.*std::cos(phase));
        for (const double scale:{1.,-.82,.48}) {
            road={a};
            for (int i=1;i<steps;++i) {
                const double t=double(i)/steps, at=t*length;
                const double fade=glm::smoothstep(0.,wave*.43,std::min(at,length-at));
                const double angle=2.*std::numbers::pi*at/wave+phase+.6*std::sin(at/246.);
                const double e=std::sin(std::numbers::pi*t);
                road.push_back(glm::mix(a,b,t)+side*(scale*(sway*e*e+wave*.059*fade*std::sin(angle))));
            }
            road.push_back(b);
            if (clear(road)) return road;
        }
        // Where relief rules out the tighter bends, try a wider traverse
        // before asking the terrain router for a path around the hill.
        road={a};
        const int n=std::max(6,int(std::ceil(length/42.)));
        for (int i=1;i<n;++i) {
            const double t=double(i)/n;
            const double sweep=sway*1.5+std::min(57.,length*.04)*std::sin(10.*t+phase);
            road.push_back(glm::mix(a,b,t)+side*(std::sin(std::numbers::pi*t)*sweep));
        }
        road.push_back(b);
        if (clear(road)) return road;
        const auto cost = [&](Point p) { return blocked(p) ? 10000.0 : 0.0; };
        road = routeOverLand(plan.island(), a, b, cost, 0.115, {34., 235., 68.}, pass ? 900.0 : 480.0);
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
    const auto wish = centre + Point{rng.uniform(-850, 850), rng.uniform(-850, 850)};
    const auto& net = plan.roads();
    const auto lo = Point(cell) * kLayoutSize;
    const Corridor clear(plan, lo, lo + kLayoutSize);
    Point access{};
    double best = 1650.0;
    std::size_t index = net.roads.size();
    for (std::size_t i = 0; i < net.roads.size(); ++i) {
        if (!net.near(i, centre, kLayoutSize * 0.5)) continue;
        const auto& road = net.roads[i];
        if (road.hood >= 0 || road.kind == RoadKind::Highway || road.slip || !plan.roadHasAccess(i)) continue;
        for (const auto p : road.pts) {
            const double d = glm::distance(p, wish);
            if (d >= best || clear.blocked(p) || plan.waterReserved(p, 65.0) || land.shore(p) < 40.0) continue;
            if (!atGrade(net,i,p)) continue;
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
            const auto p = i == 0 ? wish : centre + Point{rng.uniform(-872, 872), rng.uniform(-872, 872)};
            if (land.shore(p) < 45.0 || plan.waterReserved(p, 35.0) || clear.blocked(p)) continue;
            const double score = land.ground(p) + 360.0 * slopeAt(land, p) + 0.025 * glm::distance(p, wish);
            if (score < lowest) lowest = score, at = p;
        }
        if (!existing && lowest == 1e9) return {};
        if (existing && glm::distance(at, access) < 220.0) at = access;
    }
    const double height = land.ground(at);
    // A flat high plain should get as many links as a coastal plain.
    const double base = height <= 145. ? 0. : terrain::outer::plateLevel(
        land.seed(),at,land.shore(at),terrain::outer::province(land.seed(),at));
    const bool mountains = height - base > 145.0 || slopeAt(land, at) > 0.075;
    bool settled = existing || settlementDistrict(plan, cell) != District::Rural ||
                   plan.metro().reserveAt(cell) == ReserveUse::Fields;
    if (!settled)
        for (const auto& town : plan.towns())
            if (glm::distance(at, town.centre) < (town.city ? 14000.0 : 5200.0)) { settled = true; break; }
    const bool lakeside = plan.lake() && inBox(at, plan.lake()->lo - 3000.0, plan.lake()->hi + 3000.0);
    const double activity = noise::fbm(rng::hash(plan.seed(), 0xC012), at / 16400.0, 3);
    const double density = settled || lakeside ? 0.98 : mountains ? 0.78 + activity : 0.87 + activity;
    if (!settled && !lakeside && activity < -0.35) return {};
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

    for (const auto delta : {glm::ivec2(1, 0), {0, 1}, {1, 1}, {-1, 1}}) {
        const auto b = get(plan, cell + delta)->junction;
        if (b.density <= 0.0 || glm::distance(a.at, b.at) < 120.0) continue;
        if (a.existing && b.existing && a.road == b.road && a.at == a.access && b.at == b.access) continue;
        const bool diagonal = delta.x != 0 && delta.y != 0;
        const double length = glm::distance(a.at, b.at);
        if (diagonal) {
            const auto c = get(plan, cell + glm::ivec2(delta.x, 0))->junction;
            const auto d = get(plan, cell + glm::ivec2(0, delta.y))->junction;
            if (c.density > 0 && d.density > 0 && glm::distance(c.at, d.at) < length) continue;
        }
        Rng rng(rng::hash(plan.seed(), 0xC013, cell.x, cell.y, delta.x, delta.y));
        const double weight = 1.0 - 0.55 * glm::smoothstep(1650.0, 3450.0, length);
        const double activity = (a.density + b.density) * 0.5;
        // Remote districts have no local streets to fill gaps when a
        // new ridge cuts a route. Try more cardinal links there, keeping
        // every existing path and the same slope and crossing limits.
        const bool remote=!a.settled && !b.settled && !a.existing && !b.existing;
        const double chance=remote ? (diagonal ? .94 : .99) : (diagonal ? .83 : .76);
        // Give adjoining districts a second way round more often. Each
        // extra route must still reach a surveyed junction at both ends.
        const double roll=rng.uniform();
        const bool extra=roll>activity*weight*chance;
        if (extra && roll>activity*weight*(chance+(diagonal ? .14 : .21))) continue;
        const auto other = Point(cell + delta) * kLayoutSize;
        const Corridor corridor(plan, glm::min(lo, other), glm::max(lo, other) + kLayoutSize);
        const bool pass = a.mountain || b.mountain;
        auto path = corridor.connect(a.at, b.at, rng, pass);
        if (path.empty()) continue;
        const bool settled=a.settled || b.settled;
        const float pick=rng.uniform();
        const bool narrow=pick<(settled ? .29f : pass ? .56f : .44f);
        const bool dirt=pick<(settled ? .055f : pass ? .135f : .10f);
        const double width=dirt ? 5.6 : extra || narrow || pick<.81f ? rng.uniform(5.55f,6.65f) : 7.2;
        routes.push_back({RoadKind::Collector, width, 0.0, -1, false, std::move(path), diagonal ? 4 : delta.x, -1});
        routes.back().dirt=dirt;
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
    const bool dirt=dirtAccess(plan,end,rng::hash(plan.seed(),0xC01A,cell.x,cell.y));
    routes.push_back({RoadKind::Collector, dirt ? 3.9 : 4.8, 0.0, -1, true, std::move(spur), 2, -1});
    routes.back().dirt=dirt;
}

void CountryRoads::settle(const Plan& plan, glm::ivec2 cell, Survey& tile) const {
    std::call_once(tile.settled, [&] {
        const auto& j = tile.junction;
        if (j.density <= 0.0 || plan.showcase() != Showcase::None) return;
        tile.access = j.existing && j.at == j.access;
        for (const auto offset : {glm::ivec2(0, 0), {-1, 0}, {0, -1}, {-1, -1}, {1, -1}}) {
            const auto owner = cell + offset;
            const auto source = get(plan, owner);
            std::call_once(source->routed, [&] { route(plan, owner, *source); });
            for (const auto& road : source->routes.roads) {
                if (road.deadEnd) continue;
                const auto a = road.pts.front(), b = road.pts.back();
                if (a != j.at && b != j.at) continue;
                const auto other = a == j.at ? b : a;
                if (j.existing && other == j.access) tile.access = true;
                else tile.neighbours.push_back(layoutAt(other));
            }
        }
        if (tile.neighbours.empty() && !tile.access) return;
        Rng rng(rng::hash(plan.seed(), 0xC017, cell.x, cell.y));
        const bool terminal = tile.neighbours.size() == 1 && !tile.access;
        if (!rng.chance(terminal ? 0.58f : j.settled ? 0.43f : j.mountain ? 0.16f : 0.25f) ||
            settlementDistrict(plan, cell) != District::Rural || plan.metro().reserveAt(cell) != ReserveUse::None) return;
        const auto scale = rng.uniform();
        const double radius = scale < 0.44f ? 215.0 : scale < 0.8f ? 355.0 : 680.0;
        RoadView raw;
        collect(plan, raw, j.at - radius - 85.0, j.at + radius + 85.0, true);
        auto homes = std::make_shared<LayoutTile>();
        homes->cell = cell;
        if (radius > 300.0 || terminal) {
            const auto lo = Point(cell) * kLayoutSize;
            const Corridor corridor(plan, lo, lo + kLayoutSize);
            villageStreet(plan, *homes, raw, j.at, radius, rng, [&](const auto& path) { return corridor.clear(path); });
        }
        countryLots(plan, *homes, raw, j.at, radius);
        if (homes->plots.size() >= 6) tile.homes = std::move(homes);
    });
}

}
