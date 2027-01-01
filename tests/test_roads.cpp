#include "gen/road_parts.hpp"
#include "plan.hpp"
#include "feature_plan.hpp"

#include <doctest.h>

#include <chrono>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

using namespace town;

namespace {

std::pair<long long, long long> key(glm::dvec2 p) {
    return {std::llround(p.x * 100.0), std::llround(p.y * 100.0)};
}

}              

TEST_CASE("streets: inside their neighbourhood, not a grid, some cul-de-sacs") {
    const town::Plan& plan = featurePlan42();
    int streets = 0, deadEnds = 0;
    std::set<int> hoods;
    const std::vector<glm::dvec2>& ring = plan.roads().roads[0].pts;
    const auto onRing = [&](glm::dvec2 p) { return std::find(ring.begin(), ring.end(), p) != ring.end(); };
    for (const Road& r : plan.roads().roads) {
        if (r.hood < 0) continue;
        CAPTURE(r.hood);
        ++streets;
        deadEnds += r.deadEnd;
        hoods.insert(r.hood);
        CHECK(r.pts.size() >= 2);
        for (std::size_t i = 1; i < r.pts.size(); ++i) {
            const glm::dvec2 mid = (r.pts[i - 1] + r.pts[i]) * 0.5;
            if (r.hood > 0 && (onRing(r.pts[i - 1]) || onRing(r.pts[i]))) continue;                       
            const Region g = plan.region(mid);
            CHECK_MESSAGE(g.hood == r.hood, "segment midpoint ", mid.x, ", ", mid.y, " at index ", i);
            if (r.hood == 0) CHECK(glm::length(mid) >= kPlazaClear - 1.0);
        }
    }
    CHECK(hoods.size() >= 4);
    CHECK(streets >= 30);
    CHECK(deadEnds >= 5);
                                                                               
    std::set<long long> dirs;
    for (const Road& r : plan.roads().roads)
        if (r.hood > 0 && plan.hoods()[std::size_t(r.hood)].zone == grid::Zone::Residential)
            for (std::size_t i = 1; i < r.pts.size(); ++i) {
                const glm::dvec2 d = r.pts[i] - r.pts[i - 1];
                dirs.insert(std::llround(std::fmod(std::atan2(d.y, d.x) + 6.3, 3.14159265) * 20.0));
            }
    CHECK(dirs.size() >= 12);
}

TEST_CASE("an isolated village can join a through road between towns") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2) { return 20.0; });
    const auto centre = land.mainCentre();
    const auto home = centre - glm::dvec2(18000.0, 0.0);
    const auto village = centre + glm::dvec2(0.0, 750.0);
    std::vector<town::Town> towns(2);
    towns[0].centre = home;
    towns[1].centre = village;
    towns[1].village = true;
    town::RoadNet net;
    net.roads.push_back({RoadKind::Ring, kRingWidth, 0.0, -1, false, {home, centre + glm::dvec2(2000.0, 0.0)}});
    net.roads.push_back({RoadKind::Street, 5.0, 0.0, 0, false, {village, village + glm::dvec2(0.0, 40.0)}});
    net.roads.back().town = 1;

    REQUIRE(town::linkIsolatedTowns(net, land, towns, {}));
    REQUIRE(net.roads.size() == 3);
    CHECK(net.roads.back().pts.front() == village);
    CHECK(net.roads.back().pts.back() == centre);
    CHECK(net.roads.front().pts[1] == centre);
}

TEST_CASE("road network: ring round downtown to the shore, everything connected") {
    for (std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const town::Plan& plan = planOf(seed);
        const Road& ring = plan.roads().roads.at(0);
        CHECK(ring.kind == RoadKind::Ring);
        double lo = 1e9, hi = 0.0;
                                                                                        
        std::size_t a = 1, b = ring.pts.size() - 2;
        while (a < b && glm::length(ring.pts[a]) > kRingMaxRadius + 1e-6) ++a;
        while (b > a && glm::length(ring.pts[b]) > kRingMaxRadius + 1e-6) --b;
        for (std::size_t i = 1; i + 1 < ring.pts.size(); ++i) {
            const double r = glm::length(ring.pts[i]);
            if (i < a) CHECK(segmentDistance(ring.pts[i], ring.pts.front(), ring.pts[a]) < 1e-3);
            if (i > b) CHECK(segmentDistance(ring.pts[i], ring.pts[b], ring.pts.back()) < 1e-3);
            if (i < a || i > b) continue;
            CHECK(r >= kRingMinRadius - 1e-6);
            CHECK(r <= kRingMaxRadius + 1e-6);
            lo = std::min(lo, r), hi = std::max(hi, r);
        }
        CHECK(hi - lo > 120.0);                             
                                                              
        std::set<std::pair<long long, long long>> ringPts;
        for (const glm::dvec2 p : ring.pts) ringPts.insert(key(p));
        int joins = 0;
        for (const Road& r : plan.roads().roads)
            if (r.hood >= 0) joins += int(ringPts.count(key(r.pts.front())) + ringPts.count(key(r.pts.back())));
        CHECK(joins >= 8);
        CHECK(plan.island().shore(ring.pts.front()) < 110.0);
        CHECK(plan.island().shore(ring.pts.back()) < 110.0);

                                                                               
        std::map<std::pair<long long, long long>, std::vector<std::pair<long long, long long>>> adj;
        for (const Road& r : plan.roads().roads) {
            if (r.continental) continue;                                                          
            for (std::size_t i = 1; i < r.pts.size(); ++i) {
                adj[key(r.pts[i - 1])].push_back(key(r.pts[i]));
                adj[key(r.pts[i])].push_back(key(r.pts[i - 1]));
            }
        }
        std::set<std::pair<long long, long long>> seen{key(ring.pts[5])};
        std::vector<std::pair<long long, long long>> todo{key(ring.pts[5])};
        while (!todo.empty()) {
            const auto k = todo.back();
            todo.pop_back();
            for (const auto& n : adj[k])
                if (seen.insert(n).second) todo.push_back(n);
        }
                                                                                
        std::size_t far = 0;
        for (const auto& [k, n] : adj) far += plan.island().farShore(glm::dvec2(k.first, k.second) / 100.0) > 0.0;
        CHECK(far > 500);
        CHECK(seen.size() == adj.size());
    }
}

TEST_CASE("roads: no cul-de-sac bulb reaches another road") {
    const town::Plan& plan = featurePlan42();
    const auto& roads = plan.roads().roads;
    int bulbs = 0, urbanBulbs = 0;
    for (const town::Road& r : roads) {
        if (!r.deadEnd) continue;
        ++bulbs;
        if (r.hood >= 0 && !plan.hoods()[std::size_t(r.hood)].village) ++urbanBulbs;
        const glm::dvec2 e = r.pts.back();
        for (const town::Road& o : roads) {
            bool over = false;                                                 
            for (const town::Viaduct& v : plan.roads().viaducts)
                over = over || (&roads[v.road] == &o && v.clearUnder(town::arcLength(o, e)));
            for (std::size_t k = 1; &o != &r && !over && k < o.pts.size(); ++k)
                CHECK(town::segmentDistance(e, o.pts[k - 1], o.pts[k]) - o.halfCorridor() >= r.width * 0.5 + 3.5 + r.sidewalk);
        }
    }
    CHECK(bulbs > 5);
    CHECK(urbanBulbs * 20 < int(roads.size()));
}

TEST_CASE("farm tracks: every farmstead has one, from its yard to a road, clear of crop fields") {
    const town::Plan& plan = featurePlan42();
    const int n = int(std::ceil(grid::kWorldHalf / town::kFarmPitch));
    int farmsteads = 0, sites = 0;
    for (int j = -n; j < n; ++j)
        for (int i = -n; i < n; ++i) {
            const town::Farm f = town::farm(plan.seed(), i, j);
            if (plan.island().shore(f.site) < 0.0 || !town::hasFarmstead(plan.island(), plan.hoods(), plan.roads(), f))
                continue;
            ++sites;                                                               
            if (!plan.farmstead(f)) continue;
            ++farmsteads;
            const auto t = std::find_if(plan.tracks().begin(), plan.tracks().end(),
                                        [&](const town::Track& tr) { return tr.farmI == i && tr.farmJ == j; });
            REQUIRE(t != plan.tracks().end());
            CHECK(glm::length(t->pts.front() - f.site) < 1e-6);
            double road = 1e9;                                 
            for (const town::Road& r : plan.roads().roads)
                for (std::size_t k = 1; k < r.pts.size(); ++k)
                    road = std::min(road, town::segmentDistance(t->pts.back(), r.pts[k - 1], r.pts[k]));
            CHECK(road < 0.01);
        }
    CHECK(farmsteads > 10);
    CHECK(farmsteads > sites * 9 / 10);
    const auto withinSweep = std::count_if(plan.tracks().begin(), plan.tracks().end(), [n](const town::Track& t) {
        return t.farmI >= -n && t.farmI < n && t.farmJ >= -n && t.farmJ < n;
    });
    CHECK(withinSweep == farmsteads);
}

TEST_CASE("downtown links: streets carry on past the ring, near neighbourhoods reach the ring, crossings are junctions") {
    for (std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const town::Plan& plan = planOf(seed);
        const std::vector<Road>& roads = plan.roads().roads;
        std::set<std::pair<long long, long long>> ringPts, hoodPts[64];
        for (const glm::dvec2 p : roads[0].pts) ringPts.insert(key(p));
        for (const Road& r : roads)
            if (r.hood >= 0 && r.hood < 64)
                for (const glm::dvec2 p : r.pts) hoodPts[r.hood].insert(key(p));
                                                                                     
        const auto raised = [&](std::size_t i, glm::dvec2 p) {
            for (const Viaduct& v : plan.roads().viaducts)
                if (v.road == i && v.over(arcLength(roads[i], p))) return true;
            return false;
        };
        int crossings = 0;
        const auto& bounds = plan.roads().bounds;
        for (std::size_t i = 0; i < roads.size(); ++i)
            for (std::size_t j = i + 1; j < roads.size(); ++j) {
                if (glm::any(glm::lessThan(bounds[i].hi, bounds[j].lo)) || glm::any(glm::lessThan(bounds[j].hi, bounds[i].lo))) continue;
                for (std::size_t a = 1; a < roads[i].pts.size(); ++a)
                    for (std::size_t b = 1; b < roads[j].pts.size(); ++b) {
                        const auto x = segmentCross(roads[i].pts[a - 1], roads[i].pts[a], roads[j].pts[b - 1], roads[j].pts[b]);
                        if (!x || x->x <= 1e-6 || x->x >= 1.0 - 1e-6 || x->y <= 1e-6 || x->y >= 1.0 - 1e-6) continue;
                        const glm::dvec2 p = glm::mix(roads[i].pts[a - 1], roads[i].pts[a], x->x);
                        if (raised(i, p) || raised(j, p)) continue;
                        ++crossings;
                        MESSAGE("crossing at " << p.x << ", " << p.y << ": kinds " << int(roads[i].kind) << " and " << int(roads[j].kind)
                                               << ", indices " << i << ", " << j << ", slip roads " << roads[i].slip << ", " << roads[j].slip
                                               << ", towns " << roads[i].town << " and " << roads[j].town << ", hoods " << roads[i].hood << " and " << roads[j].hood);
                    }
            }
        CHECK(crossings == 0);
                                                                                     
        int links = 0;
        for (const Road& r : roads)
            if (r.hood < 0 && r.kind == RoadKind::Arterial && hoodPts[0].count(key(r.pts.front())))
                for (std::size_t h = 1; h < plan.hoods().size() && h < 64; ++h) links += hoodPts[h].count(key(r.pts.back())) > 0;
        CHECK(links >= 3);
                                                                                                
        for (std::size_t h = 1; h < plan.hoods().size() && h < 64; ++h) {
            const Neighbourhood& nb = plan.hoods()[h];
            if (hoodPts[h].empty() || glm::length(nb.centre - grid::kTownCentre) > kRingArterialReach) continue;
            CAPTURE(h);
            bool reached = false;
            for (const auto& p : hoodPts[h]) reached = reached || ringPts.count(p);
            for (const Road& r : roads)
                if (r.hood < 0 && r.kind != RoadKind::Ring)
                    reached = reached || (ringPts.count(key(r.pts.front())) && hoodPts[h].count(key(r.pts.back()))) ||
                              (ringPts.count(key(r.pts.back())) && hoodPts[h].count(key(r.pts.front())));
            CHECK(reached);
        }
    }
}

TEST_CASE("small centres: a few large neighbourhoods, a short-block grid joined to the rest, downtown plots") {
    for (const std::uint32_t seed : {42u, 7u}) {
        CAPTURE(seed);
        const town::Plan& plan = planOf(seed);
        int centres = 0;
        for (std::size_t h = 1; h < plan.hoods().size(); ++h) {
            const Neighbourhood& nb = plan.hoods()[h];
            if (nb.centreReach <= 0.0 || nb.zone == grid::Zone::Downtown) continue;                        
            CAPTURE(h);
            centres += nb.town == 0;                                     
            CHECK(!nb.suburb);
            CHECK((nb.zone == grid::Zone::Residential || nb.zone == grid::Zone::Office));
                                                                             
            int gridStreets = 0, joins = 0;
            double length = 0.0;
            for (const Road& r : plan.roads().roads) {
                if (r.hood != int(h) || r.width != kCentreStreet) continue;
                ++gridStreets;
                for (const glm::dvec2& p : r.pts) CHECK(nb.inCentre(p, 1.0));
                for (std::size_t k = 1; k < r.pts.size(); ++k) {
                    const glm::dvec2 d = r.pts[k] - r.pts[k - 1];
                    length += glm::length(d);
                    const double along = std::max(std::abs(glm::dot(d, nb.u())), std::abs(glm::dot(d, nb.v())));
                    CHECK(along > 0.97 * glm::length(d));
                }
            }
            CHECK(length > 500.0);
                                                  
            for (const Road& r : plan.roads().roads) {
                if (r.hood != int(h)) continue;
                const bool starts = nb.inCentre(r.pts.front(), 1.0), ends = nb.inCentre(r.pts.back(), 1.0);
                joins += starts != ends;
            }
            CHECK(gridStreets >= 4);
            CHECK(joins >= 2);
                                                                                                    
            int city = 0, other = 0;
            for (const Plot& p : plan.plots()) {
                if (p.hood != int(h)) continue;
                if (p.zone == grid::Zone::Downtown && !p.civic && !p.square) {
                    ++city;
                    CHECK(nb.inCentre(p.centre, kCentreFringe + 40.0));

                    CHECK((p.size.x < 36.0 || (p.size.x >= 42. && p.size.x <= 76. &&
                                              p.size.y >= 36. && p.size.y <= 60.)));
                } else {
                    ++other;
                }
            }
            MESSAGE("centre of hood " << h << " at " << int(nb.centre.x) << ", " << int(nb.centre.y) << ": " << gridStreets << " grid streets (" << int(length) << " m), " << city << " city plots, "
                                      << other << " others");
            CHECK(city >= (nb.town == 0 ? 25 : 15));                                 
            CHECK(other > (nb.town == 0 ? 20 : 8));                    
            CHECK(plan.zoneAt(nb.centre + glm::dvec2(10.0, 10.0)) == grid::Zone::Downtown);
        }
        CHECK(centres == kCentres);
    }
}

TEST_CASE("plan construction benchmark" * doctest::test_suite("benchmark")) {
    const auto t0 = std::chrono::steady_clock::now();
    const town::Plan plan(7);
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    MESSAGE("plan built in " << s << " s");
    CHECK_FALSE(plan.roads().roads.empty());
}

TEST_CASE("streets: the other towns' streets wind up hills, few steep stretches") {
    const town::Plan& plan = featurePlan42();
    int segs = 0, steep = 0, hilly = 0;
    for (const town::Road& r : plan.roads().roads) {
        if (r.kind != town::RoadKind::Street || r.hood < 0 || plan.hoods()[std::size_t(r.hood)].town == 0) continue;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 a = r.pts[k - 1], b = r.pts[k];
            const double len = glm::length(b - a);
            if (len < 8.0) continue;
            ++segs;
            const double grade = std::abs(plan.island().height(b) - plan.island().height(a)) / len;
            steep += grade > 0.12;
            const glm::dvec2 m = (a + b) * 0.5;
            const double across = std::abs(plan.island().height(m + glm::dvec2(10.0, 0.0)) - plan.island().height(m - glm::dvec2(10.0, 0.0))) / 20.0;
            hilly += across > 0.07;
        }
    }
    MESSAGE(segs << " street stretches in the other towns, " << steep << " steeper than 12 %, " << hilly << " on slopes over 7 %");
    CHECK(segs > 1000);
    CHECK(steep < segs / 50);
    CHECK(hilly > 0);
}

TEST_CASE("continental road cuts continue on either side of a bridge") {
    terrain::Island land(42);
    static int samples;
    samples = 0;
    land.setGroundProfile([](std::uint64_t, glm::dvec2 p) { ++samples; return 20.0 + .35 * (p.y - 1000.0); });
    town::RoadNet net;
    net.roads.push_back({town::RoadKind::Arterial, 10.0, 0.0, -1, false, {{1000.0, 1000.0}, {1400.0, 1000.0}}});
    net.roads.back().continental = true;
    net.viaducts.emplace_back();
    net.viaducts.back().s0 = 120.0;
    net.viaducts.back().s1 = 280.0;
    const auto cuts = town::roadCuts(net, land);
    CHECK(samples == 0);
    CHECK(cuts.apply({-10000., -10000.}, 35.) == 35.);
    CHECK(samples == 0);
    for (const double x : {1050.0, 1200.0, 1350.0}) {
        const glm::dvec2 point(x, 1004.0);
        const double ground = land.groundBeforeRoadCuts(point);
        if (x == 1200.0) CHECK(cuts.apply(point, ground) == ground);
        else CHECK(cuts.apply(point, ground) < ground - 1.0);
        const auto count = samples;
        (void)cuts.apply(point, ground);
        CHECK(samples == count);
    }
}

TEST_CASE("an overlapping street suppresses a dead-end bulb") {
    town::RoadNet net;
    net.roads.resize(2);
    auto& bulb = net.roads[0];
    bulb.pts = {{0, 0}, {0, 50}}, bulb.width = 8, bulb.sidewalk = 2, bulb.deadEnd = true;
    net.roads[1].pts = {{-25, 60}, {25, 60}}, net.roads[1].width = 6;
    gen::roadparts::Near near;
    near.net = &net;
    near.roads = {&bulb, &net.roads[1]};
    near.collectBulbs();
    CHECK_FALSE(near.hasBulb(&bulb));
    net.roads[1].pts = {{-25, 70}, {25, 70}};
    near.collectBulbs();
    CHECK(near.hasBulb(&bulb));
}

TEST_CASE("a tight sidewalk junction closes its outside banks with upward faces") {
    const auto& island = featurePlan42().island();
    town::RoadNet net;
    net.roads.resize(2);
    net.roads[0].pts = {{30, 90}, {90, 90}, {150, 90}};
    net.roads[1].pts = {{90, 90}, {90, 150}};
    for (auto& road : net.roads) road.width = 8, road.sidewalk = 2;
    gen::roadparts::Near near;
    near.net = &net;
    near.roads = {&net.roads[0], &net.roads[1]};
    std::vector<Vertex> mesh;
    gen::roadparts::Ctx ctx{island, {0, 0}, {}, 0, MeshBuilder(mesh)};
    gen::roadparts::addCorners(ctx, near);
    int banks = 0;
    for (std::size_t i = 0; i + 2 < mesh.size(); i += 3) {
        if (mesh[i].material != std::uint32_t(Material::Ground)) continue;
        ++banks;
        INFO(mesh[i].pos.x << ' ' << mesh[i].pos.z << " / " << mesh[i + 1].pos.x << ' ' << mesh[i + 1].pos.z
             << " / " << mesh[i + 2].pos.x << ' ' << mesh[i + 2].pos.z);
        CHECK(glm::cross(mesh[i + 1].pos - mesh[i].pos, mesh[i + 2].pos - mesh[i].pos).y > 0.0f);
    }
    CHECK(banks == 8);
}
#include "esplanades.hpp"
