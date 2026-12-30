#pragma once

#include "village_access.hpp"
#include "road_components.hpp"

#include <doctest.h>
#include <algorithm>
#include <set>

inline void checkPhysicalVillageExits(const town::Plan& plan) {
    town::RuralNetwork network(plan);
    std::vector<town::RuralNetwork::Cost> gates;
    const auto add=[&](glm::dvec2 gate) {
        const auto i=network.ids.find(town::JunctionKey(gate));
        if (i!=network.ids.end()) gates.emplace_back(0.,i->second);
    };
    for (const auto& field:plan.airfields()) add(field.gate());
    for (const auto& port:plan.harbours()) add(port.gate());
    REQUIRE(!gates.empty());
    const auto villages=std::count_if(plan.towns().begin(),plan.towns().end(),[](const auto& t){return t.village;});
    REQUIRE(villages>500);
    CHECK(network.villages.size()==std::size_t(villages));
    const auto check=[&](bool inbound) {
        std::vector<double> distance(network.nodes.size(),1.e20);
        network.relax(distance,gates);
        for (auto k:network.villages) {
            CAPTURE(inbound);
            CAPTURE(network.nodes[k].p.x);
            CAPTURE(network.nodes[k].p.y);
            CHECK(distance[k]<1.e19);
        }
    };
    check(false);
    // Reverse the directed graph so a one-way motorway ramp pointing
    // out of town does not double as an entrance.
    std::vector<std::vector<std::pair<int,double>>> reverse(network.nodes.size());
    for (int i=0;i<int(network.nodes.size());++i)
        for (auto [k,d]:network.nodes[i].back) reverse[k].emplace_back(i,d);
    for (std::size_t i=0;i<reverse.size();++i) network.nodes[i].back=std::move(reverse[i]);
    check(true);
    town::RoadComponents components(plan.roads());
    std::set<std::size_t> roots;
    for (auto i:network.villages) {
        const auto root=components.rootAt(network.nodes[i].p);
        REQUIRE(root);
        roots.insert(*root);
    }
    MESSAGE(villages," villages, ",roots.size()," physical road networks including separate islands");
    CHECK(roots.size()<=21);
}

TEST_CASE("village roads: a regional village can reach a physical gate in both directions" * doctest::test_suite("full")) {
    // The village near (-67 km,-14 km) used to have twelve local roads
    // and no exit. Include the other shores of the same chart too.
    checkPhysicalVillageExits(town::Plan(town::planet(42)[3]));
}

TEST_CASE("village roads: gates beyond the desert mountain wall remain reachable" * doctest::test_suite("full")) {
    // Two settlements near (50 km,-3 km) shared 91 streets behind the
    // ridge but could not drive out. A terminal street can now take a
    // through road. Check the real topology after all routes are added.
    checkPhysicalVillageExits(town::Plan(town::planet(42)[7]));
}
