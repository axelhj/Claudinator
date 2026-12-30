#pragma once
#include "plan.hpp"
#include "gen/cell.hpp"
#include "road_components.hpp"
#include "terrain_outer.hpp"
#include <doctest.h>
#include <algorithm>
#include <numeric>
#include <unordered_map>
#include <unordered_set>

inline void checkCityRoads(const town::Plan& plan) {
    for (const auto& [key, tile] : plan.metro().districts()) {
        const auto corner = glm::dvec2(tile.cell) * town::kLayoutSize;
        for (int i = 0; i <= 4; ++i) {
            const auto p = corner + glm::dvec2(0, i * town::kLayoutSize / 4);
            CHECK(std::abs(plan.metro().builtCoverage(p - glm::dvec2(.001, 0)) -
                           plan.metro().builtCoverage(p + glm::dvec2(.001, 0))) < .01f);
        }
    }
    for (const auto& city : plan.metro().metros()) {
        double nearest = 1e18;
        for (const auto& road : plan.roads().roads) {
            if (road.kind != town::RoadKind::Highway && road.kind != town::RoadKind::Arterial) continue;
            for (std::size_t k = 1; k < road.pts.size(); ++k)
                nearest = std::min(nearest, town::segmentDistance(city.centre, road.pts[k - 1], road.pts[k]));
        }
        CAPTURE(city.centre.x);
        CAPTURE(city.centre.y);
        CAPTURE(nearest);
        CHECK(nearest < 300.0);
        CHECK(plan.island().shore(city.centre) > 0.0);
    }
}

inline void checkContinentalVillages(const town::Plan& plan, int remoteAirports) {
    CHECK(remoteAirports >= 18);
    const auto& roads = plan.roads().roads;
    std::vector<std::size_t> parent(roads.size());
    std::iota(parent.begin(), parent.end(), 0);
    const auto root = [&](std::size_t i) {
        while (parent[i] != i) {
            parent[i] = parent[parent[i]];
            i = parent[i];
        }
        return i;
    };
    std::unordered_map<std::uint64_t, std::size_t> junctions;
    for (std::size_t i = 0; i < roads.size(); ++i)
        for (const auto p : roads[i].pts) {
            const auto key = grid::pack(std::int32_t(std::llround(p.x * 100.0)),
                                        std::int32_t(std::llround(p.y * 100.0)));
            const auto [it, inserted] = junctions.emplace(key, i);
            if (!inserted) parent[root(i)] = root(it->second);
        }

    std::unordered_map<std::size_t, std::unordered_set<std::size_t>> citiesByNetwork;
    for (std::size_t i = 0; i < roads.size(); ++i)
        if (roads[i].kind == town::RoadKind::Highway || roads[i].kind == town::RoadKind::Arterial)
            for (std::size_t k = 1; k < roads[i].pts.size(); ++k)
                for (std::size_t m = 0; m < plan.metro().metros().size(); ++m)
                    if (town::segmentDistance(plan.metro().metros()[m].centre, roads[i].pts[k - 1], roads[i].pts[k]) < 100.0)
                        citiesByNetwork[root(i)].insert(m);

    const auto main = std::max_element(citiesByNetwork.begin(), citiesByNetwork.end(), [](const auto& a, const auto& b) {
        return a.second.size() < b.second.size();
    });
    REQUIRE(main != citiesByNetwork.end());
    const auto& centres = plan.metro().metros();
    int big = 0, onBackbone = 0;
    for (std::size_t n = 2; n < centres.size(); ++n) {
        big += centres[n].population >= 480000;
        onBackbone += main->second.contains(n);
    }
    MESSAGE(big, " regional centres at city scale, ", onBackbone, " regional centres on the connected road network");
    CHECK(big >= 3);


    // The straits split the outer continents into several inhabited islands.
    // Count each city once, even where two networks pass near its centre.
    // The backbone should still serve at least two thirds of the regional cities.
    CHECK(3 * onBackbone >= 2 * int(centres.size() - 2));
    std::unordered_set<std::size_t> overseas;
    for (const auto& [id, cities] : citiesByNetwork)
        if (id != main->first && cities.size() > 1)
            for (auto city : cities)
                if (!main->second.contains(city)) overseas.insert(city);
    CHECK(overseas.size() >= 3);
    // A one-city island has no second city to link by road. Apart from
    // those islands allow up to two remote airport towns without a peer.
    // Every exception must have a nearby airfield and a road to it.
    const auto islandId=[&](glm::dvec2 position) {
        const auto& land=plan.island();
        const auto d=position-land.mainCentre(),axis=-land.beachDir();
        const glm::dvec2 p(glm::dot(d,axis),glm::dot(d,glm::dvec2(-axis.y,axis.x)));
        return terrain::outer::landmass(land.seed(),land.planetary() ? terrain::outer::chartPoint(p,false) : p);
    };
    int isolated=0;
    for (std::size_t n=0;n<centres.size();++n) {
        if (main->second.contains(n) || overseas.contains(n)) continue;
        const int group=islandId(centres[n].centre);
        CAPTURE(n);
        CAPTURE(group);
        const auto neighbours=std::count_if(centres.begin(),centres.end(),[&](const auto& city) {
            return islandId(city.centre)==group;
        });
        if (neighbours>1) ++isolated;
        CHECK(n>=2);
        CHECK(std::any_of(plan.airfields().begin(),plan.airfields().end(),[&](const auto& f) {
            const auto p=f.accessEnd();
            const auto& land=plan.island();
            const auto distance=glm::dot(p-land.mainCentre(),land.beachDir());
            if ((distance<420000. && distance>-900000.) || glm::distance(p,centres[n].centre)>10000.) return false;
            const auto gate=f.gate();
            const auto it=junctions.find(grid::pack(std::int32_t(std::llround(gate.x*100.)),
                                                    std::int32_t(std::llround(gate.y*100.))));
            return it!=junctions.end() && citiesByNetwork.contains(root(it->second)) &&
                   citiesByNetwork.at(root(it->second)).contains(n);
        }));
    }
    CHECK(isolated<=2);
    const auto mainlandRoot = main->first;
    int distant[2]{};
    for (const auto& city : centres) {
        const auto& land=plan.island();
        const double along=glm::dot(city.centre-land.mainCentre(),-land.beachDir());
        if (std::abs(along)>890000. && city.population>=600000) ++distant[along<0];
    }
    MESSAGE("Cities across the two outer landmasses ",distant[0]," and ",distant[1]);
    CHECK(distant[0]>=3);
    CHECK(distant[1]>=3);

    std::unordered_set<std::size_t> airportNetworks;
    for (const auto& field : plan.airfields()) {
        const auto gate = field.gate();
        const auto found = junctions.find(grid::pack(std::int32_t(std::llround(gate.x * 100.0)),
                                                     std::int32_t(std::llround(gate.y * 100.0))));
        if (found != junctions.end()) airportNetworks.insert(root(found->second));
    }
    for (std::size_t n=2; n<centres.size(); ++n) {
        if (main->second.contains(n)) continue;
        CHECK(std::any_of(airportNetworks.begin(), airportNetworks.end(), [&](auto root) {
            return citiesByNetwork.contains(root) && citiesByNetwork.at(root).contains(n);
        }));
    }
    int villages = 0, linkedToStart = 0, airportOnly = 0, mainlandVillages = 0;
    for (std::size_t i = 0; i < roads.size(); ++i) {
        const auto& road = roads[i];
        if (road.hood >= 0 || !road.continental || road.town <= 0 || !plan.towns()[std::size_t(road.town)].continental) continue;
        ++villages;
        linkedToStart += root(i) == root(0);
        const auto& village = plan.towns()[std::size_t(road.town)];
        CAPTURE(village.centre.x);
        CAPTURE(village.centre.y);
        const bool intercity = citiesByNetwork[root(i)].size() >= 2;
        mainlandVillages += root(i) == mainlandRoot;
        if (!intercity && airportNetworks.contains(root(i))) {
            if (airportOnly == 0) MESSAGE("airport village sample ", plan.towns()[std::size_t(road.town)].centre.x,
                                          " ", plan.towns()[std::size_t(road.town)].centre.y);
            ++airportOnly;
        }
        CHECK((intercity || airportNetworks.contains(root(i))));
        for (std::size_t j = 0; j < roads.size(); ++j)
            if (roads[j].town == road.town) CHECK(root(j) == root(i));
        const auto tile = plan.layout(town::layoutAt(village.centre));
        REQUIRE(tile);
        CHECK_FALSE(tile->plots.empty());
        town::RoadComponents local(tile->streets);
        const auto entry = local.rootAt(village.villageEntry);
        REQUIRE(entry.has_value());
        CHECK(glm::distance(road.pts.back(), village.villageEntry) < .01);
        for (std::size_t j = 0; j < tile->streets.roads.size(); ++j)
            if (tile->streets.roads[j].hood >= 0) CHECK(local.root(j) == *entry);
        for (const auto p : road.pts) {
            CHECK(plan.island().shore(p) > 0.0);
            CHECK(plan.island().reliefWeight(p) == 0.0);
        }
    }
    MESSAGE("continental villages with access roads: " << villages << ", linked to the starting town: " << linkedToStart);
    CHECK(villages >= 12);
    MESSAGE("villages on their local airport network without a mainland road link: ", airportOnly);
    CHECK(airportOnly > 0);
    CHECK(mainlandVillages > 0);
    CHECK(villages > mainlandVillages + airportOnly);
    if (plan.seed() == 42) CHECK(linkedToStart == mainlandVillages);

    const auto& land = plan.island();
    const auto inland = -land.beachDir();
    const glm::dvec2 across(-inland.y, inland.x);
    double highestRise = 0.0;
    for (double d = 125000.0; d < 320000.0; d += 8000.0)
        for (double side = -60000.0; side <= 60000.0; side += 6000.0) {
            const auto p = land.mainCentre() + inland * d + across * side;
            const double coast = land.shore(p);
            if (coast < 4400.0 || land.reliefWeight(p) < .99) continue;
            const double baseline = terrain::outer::sample(land.seed(), p, coast, 0.0, 0.0).height;
            highestRise = std::max(highestRise, land.height(p) - baseline);
        }
    MESSAGE("maximum sampled added outer relief: " << highestRise << " m");
    CHECK(highestRise > 140.0);
}

inline void checkOuterIslandSettlements(const town::Plan& plan) {
    const auto outer = terrain::outer::centre(plan.seed(), {2, 1});
    const auto tile = town::layoutAt(outer);
    const auto inSample = [&](glm::dvec2 at) {
        return glm::all(glm::lessThanEqual(glm::abs(town::layoutAt(at) - tile), glm::ivec2(12)));
    };
    const auto& airports = plan.airfields();
    const auto field = std::min_element(airports.begin(), airports.end(), [&](const auto& a, const auto& b) {
        return glm::distance(outer, a.centre) < glm::distance(outer, b.centre);
    });
    REQUIRE(field != airports.end());
    REQUIRE(inSample(field->centre));
    town::RoadComponents network(plan.roads());
    const auto gate = network.rootAt(field->gate());
    REQUIRE(gate.has_value());

    const auto& roads = plan.roads().roads;
    std::unordered_set<std::uint64_t> built;
    int villages = 0;
    for (std::size_t i = 0; i < plan.towns().size(); ++i) {
        const auto& place = plan.towns()[i];
        if (!place.village || !place.continental || !inSample(place.centre)) continue;
        bool hasAccess = false;
        for (std::size_t j = 0; j < roads.size(); ++j) {
            if (roads[j].town != int(i)) continue;
            CHECK(network.root(j) == *gate);
            hasAccess |= network.rootAt(place.villageEntry) == gate;
        }
        CHECK(hasAccess);
        const auto tile = plan.layout(town::layoutAt(place.centre));
        REQUIRE(tile);
        const auto& plots = tile->plots;
        const bool hasBuilding = std::any_of(plots.begin(), plots.end(), [&](const town::Plot& p) {
            if (p.hood != 1) return false;
            const auto cell = grid::cellAt(p.centre.x, p.centre.y);
            const auto placements = gen::planCell(plan, cell);
            return std::any_of(placements.begin(), placements.end(), [&](const auto& b) {
                return b.plot == -int(&p - plots.data()) - 2;
            });
        });
        if (hasBuilding) {
            ++villages;
            const auto cell = town::layoutAt(place.centre);
            built.insert(grid::pack(cell.x, cell.y));
        }
    }

    int lazy = 0, empty = 0;
    for (int z = -12; z <= 12; ++z)
        for (int x = -12; x <= 12; ++x) {
            const auto cell = tile + glm::ivec2(x, z);
            const auto use = town::settlementDistrict(plan, cell);
            CHECK(use == town::settlementDistrict(plan, cell));
            if (use == town::District::Rural) ++empty;
            if (use != town::District::Farmstead && use != town::District::Suburb && use != town::District::Upscale) continue;
            const auto layout = plan.layout(cell);
            const auto farm = plan.farmAt(town::layoutCentre(cell));
            if (!layout || (use == town::District::Farmstead ? !plan.farmstead(farm) : layout->plots.empty())) continue;
            town::RoadComponents local(layout->streets);
            std::unordered_set<std::size_t> connected;
            for (std::size_t i = 0; i < layout->streets.roads.size(); ++i)
                for (const auto p : layout->streets.roads[i].pts)
                    if (network.rootAt(p) == gate) connected.insert(local.root(i));
            for (std::size_t i = 0; i < layout->streets.roads.size(); ++i) {
                const auto& road = layout->streets.roads[i];
                if (road.hood >= 0 || road.dirt) CHECK(connected.contains(local.root(i)));
            }
            if (!connected.empty() && built.insert(grid::pack(cell.x, cell.y)).second) ++lazy;
        }
    MESSAGE(villages, " built villages and ", lazy, " lazy settlements with access to the island airport");
    CHECK(villages + lazy > 4);
    CHECK(empty > 500);
}

inline bool suburbanHomes(const town::Plan& plan, const town::DistrictTile& tile) {
    if (tile.use!=town::District::Suburb && tile.use!=town::District::Upscale) return false;
    const auto layout=plan.layout(tile.cell);
    if (!layout || layout->plots.size()<80) return false;
    int homes=0;
    for (const auto& [key, refs] : layout->byCell) {
        if (refs.empty()) continue;
        const auto p=layout->plots[refs.front()].centre;
        for (const auto& b : gen::planCell(plan,grid::cellAt(p.x,p.y))) {
            if (b.plot>=-1) continue;
            if (b.type==gen::BuildingType::Villa || b.type==gen::BuildingType::Victorian) ++homes;
            if (homes>=12) return true;
        }
    }
    return false;
}

inline void checkDevelopedCities(const town::Plan& plan) {
    const auto& cities = plan.metro().metros();
    int developed = 0;
    bool outerLand[2]{};
    double span = 0.;
    for (std::size_t i=0; i<cities.size(); ++i) {
        const auto& city = cities[i];
        const auto& land=plan.island();
        const double along=glm::dot(city.centre-land.mainCentre(),-land.beachDir());
        const bool remote=std::abs(along)>890000.;
        if (city.radius<12000. || (!remote && developed>=5 && span>120000.)) continue;
        const auto downtown = plan.layout(town::layoutAt(city.centre));
        if (!downtown) continue;
        int towers=0, outer=0;
        for (const auto& [key, refs] : downtown->byCell) {
            if (refs.empty()) continue;
            const auto p = downtown->plots[refs.front()].centre;
            for (const auto& b : gen::planCell(plan,grid::cellAt(p.x,p.y)))
                towers += b.plot < -1 && b.type==gen::BuildingType::HighRise;
            if (towers >= 8) break;
        }
        for (const auto& [key, tile] : plan.metro().districts()) {
            if (tile.metro!=i || glm::distance(city.centre,town::layoutCentre(tile.cell))<10000.) continue;
            if (suburbanHomes(plan,tile) && ++outer>=4) break;
        }
        MESSAGE("City ",i," at ",city.centre.x,", ",city.centre.y," towers sampled ",towers," outer suburbs ",outer);
        if (towers >= 4 && outer >= 3) {
            if (remote) outerLand[along<0]=true;
            else {
                ++developed;
                span=std::max(span,glm::distance(city.centre,cities.front().centre));
            }
        }
    }
    CHECK(outerLand[0]);
    CHECK(outerLand[1]);
    MESSAGE("Developed highway city regions ",developed,", sampled extent ",span);
    CHECK(span>120000.);
    CHECK(developed>=3);
}
