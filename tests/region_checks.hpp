#pragma once
#include "plan.hpp"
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
    CHECK(onBackbone == int(centres.size()) - 2);

    int villages = 0, linkedToStart = 0;
    for (std::size_t i = 0; i < roads.size(); ++i) {
        const auto& road = roads[i];
        if (road.hood >= 0 || !road.continental || road.town <= 0 || !plan.towns()[std::size_t(road.town)].continental) continue;
        ++villages;
        linkedToStart += root(i) == root(0);
        const auto& village = plan.towns()[std::size_t(road.town)];
        CAPTURE(village.centre.x);
        CAPTURE(village.centre.y);
        CHECK(citiesByNetwork[root(i)].size() >= 2);
        for (std::size_t j = 0; j < roads.size(); ++j)
            if (roads[j].town == road.town) CHECK(root(j) == root(i));
        CHECK(std::any_of(plan.plots().begin(), plan.plots().end(),
                          [&](const auto& plot) { return plot.hood == village.firstHood; }));
        for (const auto p : road.pts) {
            CHECK(plan.island().shore(p) > 0.0);
            CHECK(plan.island().reliefWeight(p) == 0.0);
        }
    }
    MESSAGE("continental villages with access roads: " << villages << ", linked to the starting town: " << linkedToStart);
    CHECK(villages >= 12);
    if (plan.seed() == 42) CHECK(linkedToStart == villages);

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
