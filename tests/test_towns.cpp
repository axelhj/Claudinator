#include "route.hpp"
#include "airport_checks.hpp"
#include "gen/cell.hpp"
#include "shared_plan.hpp"
#include "road_components.hpp"
#include <map>
#include <set>

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

TEST_CASE("towns and villages: apart on dry gentle land, their neighbourhoods theirs, linked by roads over land") {
    for (const std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const town::Plan& plan = planOf(seed);
        const auto& towns = plan.towns();
        const auto& hoods = plan.hoods();
        const auto localCount = std::count_if(towns.begin(), towns.end(),
                                             [](const town::Town& town) { return !town.continental; });
        REQUIRE(localCount >= 4);
        CHECK(localCount <= town::kCities + town::kIslandCities + town::kTowns + town::kVillages + town::kIslandVillages + 2);
        int far = 0, unlinked = 0, bridged = 0, villages = 0, farVillages = 0, cities = 0, farCities = 0, twins = 0;
        CHECK(towns[0].firstHood == 0);
        for (std::size_t t = 0; t < towns.size(); ++t) {
            CAPTURE(t);
            const town::Town& tw = towns[t];
            REQUIRE(tw.hoods >= 1);
            for (int h = tw.firstHood; h < tw.firstHood + tw.hoods; ++h) CHECK(hoods[std::size_t(h)].town == int(t));
            if (t == 0 || tw.continental) continue;
            const double d = glm::length(tw.centre - grid::kTownCentre);
            if (tw.far) {
                ++far;
                farVillages += tw.village;
                CHECK(plan.island().farShore(tw.centre) > 300.0);                         
            } else if (tw.village) {
                ++villages;
            } else if (tw.city) {
                CHECK(d >= town::kCityMin);
            } else {
                CHECK(d >= town::kTownMin);
                CHECK(d <= town::kTownMax);
            }
            CHECK(plan.island().shore(tw.centre) > 300.0);
            for (std::size_t o = 1; o < t; ++o)                                                            
                CHECK(glm::length(tw.centre - towns[o].centre) >=
                      (tw.twin && o == t - 1 ? town::kTwinSpacing - 1.0 : tw.village ? town::kVillageSpacing : town::kTownSpacing));
            if (tw.twin) {                                                               
                ++twins;
                CHECK(tw.linkedTo == int(t) - 1);
                CHECK(towns[t - 1].city);
                CHECK(glm::length(tw.centre - towns[t - 1].centre) == doctest::Approx(town::kTwinSpacing));
                double gap = 1e9;
                for (int a = tw.firstHood; a < tw.firstHood + tw.hoods; ++a)
                    for (int b = towns[t - 1].firstHood; b < towns[t - 1].firstHood + towns[t - 1].hoods; ++b)
                        gap = std::min(gap, glm::length(hoods[std::size_t(a)].centre - hoods[std::size_t(b)].centre));
                CHECK(gap < 700.0);                                                
            }
            if (tw.city) {                                                             
                (tw.far ? farCities : cities) += 1;
                CHECK(hoods[std::size_t(tw.firstHood)].zone == grid::Zone::Downtown);
                CHECK(hoods[std::size_t(tw.firstHood)].centreReach > 0.0);
                int grid = 0;
                for (const town::Road& r : plan.roads().roads) grid += r.hood == tw.firstHood && r.width == town::kCentreStreet;
                CHECK(grid >= 6);
                CHECK(tw.hoods >= 3);
                for (std::size_t o = 1; o < t; ++o)
                    if (towns[o].city && !(tw.twin && o == t - 1)) CHECK(glm::length(tw.centre - towns[o].centre) >= town::kCitySpacing);
            }
            if (tw.village) {                                                    
                CHECK(tw.hoods == 1);
                CHECK(hoods[std::size_t(tw.firstHood)].village);
            }
            if (tw.linkedTo < 0) {                                            
                CHECK(tw.route.empty());
                ++unlinked;
                continue;
            }
                                                                                   
            CHECK((towns[std::size_t(tw.linkedTo)].far == tw.far) != tw.bridged);
            if (tw.bridged) {
                ++bridged;
                CHECK(tw.far);
                CHECK(tw.city);
            }
            CHECK((std::size_t(tw.linkedTo) < t || tw.bridged));
                                                                                            
            REQUIRE(tw.route.size() >= 2);
            CHECK(glm::length(tw.route.front() - towns[std::size_t(tw.linkedTo)].centre) < 1e-6);
            CHECK(glm::length(tw.route.back() - tw.centre) < 1e-6);
            bool across = false;                              
            for (std::size_t k = 1; k < tw.route.size(); ++k) {
                across = across || (tw.bridged && tw.route[k - 1] == tw.bridgeA);
                if (tw.bridged && tw.route[k - 1] == tw.bridgeB) across = false;
                for (double f = 0.0; f < 1.0 && !across; f += 0.1)
                    CHECK(plan.island().shore(glm::mix(tw.route[k - 1], tw.route[k], f)) > 0.0);
            }
        }
                                                                                                    
        int links = 0, country = 0;
        for (const town::Road& r : plan.roads().roads) {
            if (r.hood >= 0 && hoods[std::size_t(r.hood)].village) CHECK(r.width < town::kParkingWidth);
            if (r.town != -1 || r.continental || r.slip) continue;
            ++links;
            country += r.kind == town::RoadKind::Arterial;
            CHECK((r.kind == town::RoadKind::Highway || (r.kind == town::RoadKind::Arterial && r.width == town::kCountryWidth)));
        }
        MESSAGE("seed " << seed << ": " << towns.size() << " towns, " << villages << " villages on the mainland, " << farVillages
                        << " on the island, " << links << " links (" << country << " country roads)");
        const auto harbourRoads = std::count_if(plan.harbours().begin(), plan.harbours().end(),
                                               [&](const town::Harbour& h) {
            if (!h.roadAccess) return false;
            const auto& roads = plan.roads().roads;
            const auto link = std::find_if(roads.begin(), roads.end(), [&](const auto& road) {
                return !road.pts.empty() && (road.pts.front()==h.gate() || road.pts.back()==h.gate());
            });
            CHECK(link != roads.end());
            return link != roads.end() && !link->continental;
        });
        const auto localAirfields = std::count_if(plan.airfields().begin(), plan.airfields().end(),
                                                  [](const town::Airfield& a) { return a.town >= 0; });
        const int access = int(localAirfields) + int(harbourRoads);
        CHECK(links == localCount - 1 - unlinked + 2 * bridged + access);
        CHECK(country == villages + farVillages + access);
        MESSAGE(cities << " cities on the mainland, " << farCities << " on the island");
        CHECK(cities == town::kCities + twins);
        CHECK(twins <= 1);
        CHECK(farCities >= 1);
        CHECK(villages >= 40);                             
        CHECK(farVillages >= 8);                                  
        CHECK(far >= 2);                               
        CHECK(unlinked == 0);
        CHECK(bridged == 1);
        CHECK(plan.roads().towns.size() == towns.size());
    }
}

TEST_CASE("route over land: round the sea and cliffs, gentle, exactly from a to b") {
    const town::Plan& plan = plan42();
    const auto& island = plan.island();
    const town::Town& t = plan.towns().at(1);
    const glm::dvec2 a = grid::kTownCentre, b = t.centre;
    const auto none = [](glm::dvec2) { return 0.0; };
    const std::vector<glm::dvec2> r = town::routeOverLand(island, a, b, none);
    REQUIRE(r.size() >= 2);
    CHECK(r.front() == a);
    CHECK(r.back() == b);
    double len = 0.0, worst = 0.0;
    for (std::size_t k = 1; k < r.size(); ++k) {
        const double seg = glm::length(r[k] - r[k - 1]);
        len += seg;
        for (double s = 0.0; s + 20.0 <= seg; s += 20.0) {
            const glm::dvec2 p = glm::mix(r[k - 1], r[k], s / seg), q = glm::mix(r[k - 1], r[k], (s + 20.0) / seg);
            CHECK(island.shore(p) > 0.0);
            worst = std::max(worst, std::abs(island.height(q) - island.height(p)) / 20.0);
        }
    }
    MESSAGE("route " << int(len) << " m, straight " << int(glm::length(b - a)) << " m, steepest 20 m " << worst);
    CHECK(len < 2.0 * glm::length(b - a));                                                           
                     
    CHECK(town::routeOverLand(island, a, b, none) == r);
                            
    CHECK(town::routeOverLand(island, a, a + island.beachDir() * 6000.0, none).empty());
                                                                                 
    const auto turns = [](const std::vector<glm::dvec2>& w) {
        int n = 0;
        for (std::size_t k = 2; k < w.size(); ++k) {
            const glm::dvec2 u = glm::normalize(w[k - 1] - w[k - 2]), v = glm::normalize(w[k] - w[k - 1]);
            n += u.x * v.y - u.y * v.x > 0.0;
        }
        return n;
    };
    const std::vector<glm::dvec2> hw = town::routeOverLand(island, a, b, none, town::kRouteMaxSlope, town::kHighwayWind);
    const std::vector<glm::dvec2> cw = town::routeOverLand(island, a, b, none, town::kRouteMaxSlope, town::kCountryWind);
    double hl = 0.0;
    for (std::size_t k = 1; k < hw.size(); ++k) {
        hl += glm::length(hw[k] - hw[k - 1]);
        CHECK(island.shore(hw[k]) > 0.0);
    }
    MESSAGE("winding highway " << int(hl) << " m, " << turns(hw) << " left turns (straight runs: " << turns(r) << ")");
    CHECK(hw.front() == a);
    CHECK(hw.back() == b);
    CHECK(hl > len);
    CHECK(turns(hw) > turns(r) + 5);
    CHECK(turns(cw) > turns(hw));
}

TEST_CASE("graded roads: a river ramp ending within rounding error of a junction keeps its pin") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2) { return 12.; });
    town::RoadNet net;
    auto& road=net.roads.emplace_back();
    road.pts={{0.,0.},{26.,0.},{76.,0.},{102.,0.}};
    auto& span=net.viaducts.emplace_back();
    span.road=0;
    span.river=true;
    span.s0=0.;
    span.s1=std::nextafter(102.,103.);
    span.a0=26.;
    span.a1=76.;
    span.h0=span.h1=12.;
    span.ramp=26.;
    span.rise=3.;
    town::gradeRoads(net,land);
    const auto& pins=road.profile().pins;
    REQUIRE(pins.size()==2);
    CHECK(pins.back().x==102.);
    CHECK(road.gradeAt(102.)==doctest::Approx(town::roadHeight(land,road.pts.back())));
    CHECK(road.gradeAt(51.)>14.9);
}

TEST_CASE("graded roads: main roads level across, over the ground, smooth along, at the draped height at junctions") {
    const town::Plan& plan = plan42();
    const auto& island = plan.island();
    const town::RoadNet& net = plan.roads();
    int graded = 0, checked = 0;
    double steepest = 0.0, highest = 0.0;                                               
    for (std::size_t ri = 0; ri < net.roads.size(); ++ri) {
        const town::Road& r = net.roads[ri];
        const bool main = r.hood < 0 && r.kind != town::RoadKind::Ring;
        bool viaduct = false;
        for (const town::Viaduct& v : net.viaducts) viaduct = viaduct || (v.road == ri && !v.localSpan());
        if (r.continental) continue;                                                         
        CHECK(!r.grade == (!main || viaduct));
        if (!r.grade) continue;
        ++graded;
                                                                         
        double len = 0.0;
        for (std::size_t k = 1; k < r.pts.size(); ++k) len += glm::length(r.pts[k] - r.pts[k - 1]);
        CHECK(r.gradeAt(0.0) == doctest::Approx(town::roadHeight(island, r.pts.front())).epsilon(1e-4));
        CHECK(r.gradeAt(len) == doctest::Approx(town::roadHeight(island, r.pts.back())).epsilon(1e-4));
        for (double x = 4.0; r.town == -1 && x <= len; x += 4.0) {
            const double rate = std::abs(r.gradeAt(x) - r.gradeAt(x - 4.0)) / 4.0;
            if (rate > steepest && rate > .2)
                MESSAGE("road ", ri, " grade ", rate, " at ", x, "/", len, " begins ", r.pts.front().x, ",", r.pts.front().y,
                        " ends ", r.pts.back().x, ",", r.pts.back().y);
            steepest = std::max(steepest, rate);
        }
                                                                                            
                                
        double s = 0.0;
        for (std::size_t k = 1; k < r.pts.size(); ++k) {
            const glm::dvec2 a = r.pts[k - 1], b = r.pts[k], d = glm::normalize(b - a), n(-d.y, d.x);
            const double seg = glm::length(b - a);
            for (double t = 0.0; t < seg; t += 50.0) {
                const glm::dvec2 p = a + d * t;
                const double g = r.gradeAt(s + t);
                                                                     
                if (std::abs(g - r.profile().baseHeight(s + t)) > 0.01) continue;
                ++checked;
                for (double o = -r.width * 0.5; o <= r.width * 0.5; o += r.width / 4.0) {
                    CHECK(g >= island.ground(p + n * o) - 0.05);
                    highest = std::max(highest, g - island.ground(p + n * o));
                }
                CHECK(town::surfaceHeight(island, net, int(ri), p) == doctest::Approx(g).epsilon(1e-4));
            }
            s += seg;
        }
    }
    MESSAGE(graded << " graded roads, " << checked << " points; steepest " << steepest << ", up to " << highest << " m over the ground");
    CHECK(graded > 10);
    CHECK(checked > 300);
    CHECK(steepest < 0.2);                                                          
}

TEST_CASE("airports: the map cycles nearby jet and widebody airports with clear aprons") {
    airport_test::checkHubs(plan42());
}

TEST_CASE("airports: seed 50 has local jet and widebody airports" * doctest::test_suite("full")) {
    airport_test::checkHubs(planOf(50));
}

TEST_CASE("airfields: the home strip, regional strips and bases are level, clear and reached by road") {
    for (const std::uint64_t seed : {42ull, 7ull}) {
        CAPTURE(seed);
        const town::Plan& plan = planOf(seed);
        const auto& fields = plan.airfields();
        REQUIRE(fields.size() >= 2);                                 
        CHECK_FALSE(fields[0].military);
        CHECK(fields[0].town == 0);
        CHECK(fields[1].military);
        const town::Town& big = plan.towns()[std::size_t(fields[1].town)];
        CHECK(big.city);
        CHECK_FALSE(big.far);
        CHECK(std::none_of(plan.towns().begin(), plan.towns().begin() + fields[1].town, [](const town::Town& t) { return t.city && !t.far; }));
        const double home0 = glm::length(fields[0].centre - grid::kTownCentre), big1 = glm::length(fields[1].centre - big.centre);
        CHECK(home0 >= town::kStripFrom);
        CHECK(home0 <= town::kStripTo);
        CHECK(big1 >= town::kBaseFrom);
        CHECK(big1 <= town::kBaseTo);
        for (std::size_t k = 2; k < fields.size(); ++k) {
            if (fields[k].town >= 0) CHECK_FALSE(plan.towns()[std::size_t(fields[k].town)].village);
            else CHECK(glm::length(fields[k].centre)>80000.);
            for (std::size_t o = 0; o < k; ++o) {
                const double spacing = fields[k].military && fields[o].military ? 8000.0 : 4400.0;
                CHECK(glm::length(fields[k].centre - fields[o].centre) > spacing);
            }
        }
        for (const town::Airfield& a : fields) {
            std::printf("seed %llu airfield %s (town %d) at (%.0f, %.0f) height %.1f along (%.2f, %.2f) side (%.2f, %.2f)\n",
                        (unsigned long long)seed, a.military ? "base" : "strip", a.town, a.centre.x, a.centre.y, a.height,
                        a.along.x, a.along.y, a.side.x, a.side.y);
            const terrain::Island& island = plan.island();
                                                       
            for (double u = -a.length * 0.5; u <= a.length * 0.5; u += 50.0)
                for (const double v : {-a.width * 0.5, 0.0, a.apronFrom(), a.apronTo()}) {
                    const glm::dvec2 p = a.at(u, v);
                    CHECK(island.ground(p) == doctest::Approx(a.height));
                    CHECK(island.shore(p) > 0.0);
                    CHECK_FALSE(plan.farmland(p));
                }
                                                                                                
            CHECK(plan.region(a.centre).hood < 0);
            bool reached = false;
            int across = 0;
            for (const town::Road& r : plan.roads().roads) {
                reached = reached || glm::length(r.pts.back() - a.gate()) < 0.5;
                for (std::size_t i = 1; i < r.pts.size(); ++i)
                    for (double t = 0.0; t <= 1.0; t += 0.02) {
                        const glm::dvec2 q = a.local(glm::mix(r.pts[i - 1], r.pts[i], t));
                        if (std::abs(q.x) < a.length * 0.5 + 20.0 && std::abs(q.y) < a.width * 0.5 + 15.0) {
                            ++across;
                            MESSAGE("runway intrusion ", r.town, " ", int(r.kind), " at ", q.x, ",", q.y,
                                    " from ", r.pts[i - 1].x, ",", r.pts[i - 1].y, " to ", r.pts[i].x, ",", r.pts[i].y);
                        }
                    }
            }
            CAPTURE(a.town);
            CAPTURE(a.centre.x);
            CAPTURE(a.centre.y);
            CHECK(across == 0);
            CHECK(reached);
        }
    }
}

TEST_CASE("every town road network reaches another settlement or an airport" * doctest::test_suite("full")) {
    for (const auto seed : {42ull, 7ull}) {
        const auto& plan = planOf(seed);
        const auto& roads = plan.roads().roads;
        town::RoadComponents network(plan.roads());
        std::set<std::size_t> airports;
        for (const auto& field : plan.airfields())
            if (const auto root = network.rootAt(field.gate())) airports.insert(*root);
        std::map<std::size_t, std::set<int>> towns;
        std::set<int> served;
        for (std::size_t i = 0; i < roads.size(); ++i) {
            const auto& road = roads[i];
            if (road.town < 0) continue;
            const auto& place = plan.towns()[road.town];
            if (road.hood < 0 && !(place.village && place.continental)) continue;
            towns[network.root(i)].insert(road.town);
            served.insert(road.town);
        }
        CAPTURE(seed);
        CHECK(served.size() == plan.towns().size());
        for (const auto& [root, places] : towns) {
            CAPTURE(*places.begin());
            CHECK((places.size() > 1 || airports.contains(root)));
        }
    }
}

TEST_CASE("hillside villages have homes at distinctly different elevations") {
    const auto& plan = plan42();
    int slopes = 0, villages = 0;
    double maxRise = 0;
    for (const auto& place : plan.towns()) {
        if (!place.village) continue;
        ++villages;
        int homes = 0;
        double low = 1e9, high = -1e9;
        std::set<std::pair<int,int>> cells;
        const auto tile = place.continental ? plan.layout(town::layoutAt(place.centre)) : nullptr;
        for (const auto& plot : tile ? tile->plots : plan.plots()) {
            if (plot.hood != (tile ? 1 : place.firstHood) || plot.square || plot.civic) continue;
            const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
            if (!cells.emplace(cell.x,cell.z).second) continue;
            for (const auto& p : gen::planCell(plan,cell)) {
                if (tile ? p.plot>=-1 : p.plot<0 || plan.plots()[std::size_t(p.plot)].hood!=place.firstHood) continue;
                if (p.type!=gen::BuildingType::Villa && p.type!=gen::BuildingType::Victorian) continue;
                low=std::min(low,double(p.base));
                high=std::max(high,double(p.base));
                ++homes;
            }
        }
        if (homes >= 8 && high-low > 15.) ++slopes;
        if (homes >= 8) maxRise = std::max(maxRise,high-low);
    }
    MESSAGE(slopes << " hillside villages of " << villages << ", maximum rise " << maxRise);
    CHECK(slopes >= 25);
    CHECK(maxRise > 30.);
}
