#pragma once

#include "village_access.hpp"
#include "road_components.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <set>

TEST_CASE("village roads: leave room for a turn before the bridge parapet") {
    town::RoadNet net;
    auto& road=net.roads.emplace_back();
    road.width=8.;
    for (int i=0;i<20;++i) road.pts.emplace_back(3.e6+i*6.,4.e6+i*8.);
    auto& deck=net.viaducts.emplace_back();
    deck.road=0;
    deck.river=true;
    deck.s0=40.; deck.s1=130.;
    const auto reserved=town::blockedVillageAnchors(net);
    for (int i=0;i<20;++i)
        CHECK(reserved.contains(town::JunctionKey(road.pts[i]))==(i>=3 && i<=14));
}

TEST_CASE("village roads: a high shore on chart three can carry a clear shipping span") {
    // The small city and its village have no airport or dock here. Survey
    // the two existing road ends without generating the whole region.
    const auto frame=town::planet(50)[3];
    terrain::Island land(frame.terrainSeed,frame.coreBounds(),
                         frame.population>=3000000 ? 48000. : terrain::kMainlandRadius,frame.home());
    land.setPlanet();
    land.extendMainland();
    const glm::dvec2 a(-21088.9171,-23315.0933),b(-21081.4930,-19664.7885);
    const auto length=glm::distance(a,b);
    const auto dir=(b-a)/length;
    auto span=town::strait::survey(land,a,b);
    REQUIRE(span);
    REQUIRE(span->pylons.size()==2);
    CHECK(span->pylons[1]-span->pylons[0]==doctest::Approx(town::kMainSpan));
    double previous=town::roadHeight(land,a),grade=0.,headroom=1.e6;
    int channel=0;
    for (double s=1.;s<length;s+=1.) {
        const auto p=a+dir*s;
        const double h=span->top(s,town::roadHeight(land,p));
        grade=std::max(grade,std::abs(h-previous));
        previous=h;
        if (land.shore(p)<0.) {
            headroom=std::min(headroom,h-town::kDeckDepth);
            if (s>span->pylons.front() && s<span->pylons.back()) ++channel;
        }
    }
    CHECK(grade<.11);
    CHECK(headroom>=town::kBridgeClear);
    CHECK(channel>=int(town::kMainSpan)-1);
    // Moving a landing to beach level must not produce a causeway.
    CHECK_FALSE(town::strait::survey(land,a+dir*190.,b));
    CHECK_FALSE(town::strait::survey(land,a,b-dir*420.));
}

inline void checkPhysicalVillageExits(const town::Plan& plan) {
    for (const auto& stop:plan.localRail().stations) if (stop.walk.road>=0) {
        const auto& walk=stop.walk;
        CAPTURE(stop.town);
        CHECK(std::abs(walk.height-stop.platform.arrival.y)<.18*glm::distance(walk.from,walk.to));
    }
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

TEST_CASE("village roads: jungle villages have an exit clear of river bridge railings" * doctest::test_suite("full")) {
    // At 35141,37991 and 39846,55477 the only two turn-offs landed
    // halfway up river ramps, under the parapet and metres below the deck.
    const auto& plan=planOf(town::planet(42)[town::kJungleRegion]);
    checkPhysicalVillageExits(plan);
    const auto& net=plan.roads();
    town::RoadComponents physical(net);
    std::set<std::size_t> routes;
    for (const auto& field:plan.airfields())
        if (const auto gate=physical.rootAt(field.gate())) routes.insert(*gate);
    // Two yards were levelled before mainland attachment and wound up
    // well inland, with 55% and 106% slopes on their gate roads.
    REQUIRE_FALSE(plan.harbours().empty());
    for (const auto& h:plan.harbours()) {
        CAPTURE(h.shore.x);
        CAPTURE(h.shore.y);
        CHECK(plan.island().shore(h.at(0.,100.))<-18.);
        CHECK(h.roadAccess);
        const auto gate=physical.rootAt(h.gate());
        REQUIRE(gate);
        CHECK(routes.contains(*gate));
    }
    town::JunctionSet raised;
    for (const auto& deck:net.viaducts) {
        const auto& road=net.roads[deck.road];
        double arc=0.;
        for (std::size_t k=0;k<road.pts.size();++k) {
            if (k) arc+=glm::distance(road.pts[k],road.pts[k-1]);
            if (arc>=deck.s1-.01) break;
            if (arc>deck.s0+.01) raised.emplace(road.pts[k]);
        }
    }
    for (const auto& road:net.roads) {
        if (road.pts.size()<2 || road.hood>=0 || std::size_t(road.town)>=plan.towns().size() ||
            !plan.towns()[road.town].village) continue;
        for (auto p:{road.pts.front(),road.pts.back()}) {
            CAPTURE(p.x);
            CAPTURE(p.y);
            CHECK_FALSE(raised.contains(town::JunctionKey(p)));
        }
    }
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
