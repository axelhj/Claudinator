#pragma once
#include "junction.hpp"
#include "mountain_grade.hpp"
#include "urban_flyovers.hpp"
#include "roads.hpp"
#include "traffic/lanes.hpp"
#include <doctest.h>
namespace motorway_test {
// The same draw path carries mountain viaducts over ravines and
// urban flyovers over district roads. Neither lower route appears
// as another permanent motorway junction in the through-road graph.
inline bool motorwayCrossing(const town::Plan& plan,const town::Viaduct& deck) {
    if (!deck.crossing) return false;
    const auto& road=plan.roads().roads[deck.road];
    if (town::engineeredPass(road)) {
        CHECK(road.kind==town::RoadKind::Collector);
        CHECK(deck.under.empty());
        CHECK_FALSE(deck.piers.empty());
        return false;
    }
    if (const auto street=town::flyovers::crossing(plan,deck)) {
        CHECK((road.kind==town::RoadKind::Arterial || road.kind==town::RoadKind::Highway));
        CHECK(deck.clearUnder(street->arc));
        const double ground=town::roadHeight(plan.island(),street->at);
        const double top=town::surfaceHeight(plan.island(),plan.roads(),int(deck.road),street->at);
        CHECK(top-ground-town::kDeckDepth>=town::kClearance);
        return false;
    }
    return true;
}

inline void coverage(const town::RoadNet& net, const traffic::Lanes& graph) {
    using Kind=town::RoadKind;
    struct Counts { int through=0, ends=0, highway=0, walk=0, narrow=0, slips=0; };
    town::JunctionMap<Counts> joins;
    for (const auto& road:net.roads) if (road.kind==Kind::Highway)
        for (auto p:road.pts) joins.try_emplace(town::JunctionKey(p));
    for (const auto& road:net.roads) for (std::size_t i=0;i<road.pts.size();++i) {
        const auto it=joins.find(town::JunctionKey(road.pts[i]));
        if (it==joins.end()) continue;
        auto& n=it->second;
        if (road.slip) { ++n.slips; continue; }
        if (i==0 || i+1==road.pts.size()) ++n.ends;
        else ++n.through;
        n.highway+=road.kind==Kind::Highway;
        n.walk+=road.sidewalk>0;
        n.narrow+=road.width<6.;
    }
    int cross=0, highway=0, walk=0, narrow=0, ends=0, tees=0, ramps=0;
    for (const auto& [key,n]:joins) {
        if (n.slips) { ++ramps; continue; }
        if (n.through>=2) {
            ++cross;
            highway+=n.highway>1;
            walk+=n.walk>0;
            narrow+=n.narrow>0;
        } else if (n.ends && n.through) ++tees;
        else if (n.ends>1) ++ends;
    }
    struct Access { int incoming=0, outgoing=0, exits=0, entries=0; bool city=false; };
    std::vector<Access> path(net.roads.size());
    for (const auto& a:graph.lanes) {
        if (a.link) continue;
        for (auto k:a.next) {
            const auto& link=graph.lanes[k];
            const auto& b=graph.lanes[link.next.front()];
            const auto& from=net.roads[a.road];
            const auto& to=net.roads[b.road];
            if (from.slip && !to.slip) {
                ++path[a.road].outgoing;
                path[a.road].entries+=to.kind==Kind::Highway;
                path[a.road].city|=to.crosstown;
            }
            if (!from.slip && to.slip) {
                ++path[b.road].incoming;
                path[b.road].exits+=from.kind==Kind::Highway;
                path[b.road].city|=from.crosstown;
            }
        }
    }
    int leaves=0, diamonds=0, cityRamps=0, on=0, off=0;
    for (std::size_t i=0;i<net.roads.size();++i) if (net.roads[i].slip) {
        CAPTURE(i);
        const auto& a=path[i];
        CHECK(a.incoming>0);
        CHECK(a.outgoing>0);
        CHECK(a.exits<=1);
        CHECK(a.entries<=1);
        CHECK(a.entries+a.exits>=1);
        // A crosstown diamond can connect two divided highways. Both
        // endpoints are motorway lanes even though it has just four ramps.
        if (a.entries && a.exits && !a.city) ++leaves;
        else {
            ++diamonds;
            if (a.entries && a.exits) ++cityRamps;
        }
        on+=a.entries;
        off+=a.exits;
    }
    CHECK(on==off);
    CHECK(on>=200);
    CHECK(leaves>=8);
    CHECK(leaves%8==0);
    CHECK(diamonds%4==0);
    CHECK(cityRamps%4==0);
    MESSAGE(on," entries and ",off," exits, ",leaves/8," cloverleaves, ",diamonds/4,
            " diamonds including ",cityRamps/4," between divided city highways");
    MESSAGE(cross," remaining through crossings at grade, ",highway," motorway/motorway, ",walk,
            " with sidewalk, ",narrow," narrow, ",tees," T junctions, ",ends," end meets, ",ramps," ramp mouths");
}
}

TEST_CASE("motorway: one-sided arterial keeps access to both directions via an underpass") {
    using namespace town;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2) { return 20.; });
    for (bool reverse : {true,false}) {
        RoadNet net;
        net.roads.push_back({RoadKind::Highway,kHighwayWidth,0.,-1,false,{{-650,0},{0,0},{650,0}}});
        net.roads.push_back({RoadKind::Arterial,10.,0.,-1,false,{{0,0},{0,480}}});
        auto& pts=net.roads.back().pts;
        if (reverse) std::reverse(pts.begin(),pts.end());
        addInterchanges(net,land);
        REQUIRE(net.viaducts.size()==1);
        REQUIRE(net.roads.size()==6);
        CHECK(std::min(net.roads[1].pts.front().y,net.roads[1].pts.back().y)<-30.);
        int west=0,east=0;
        for (const auto& r:net.roads) if (r.slip) {
            west+=r.pts.front().x<-150.;
            east+=r.pts.front().x>150.;
        }
        CHECK(west==1);
        CHECK(east==1);
    }
}

TEST_CASE("motorway: two freeways get four right and four loop turns on a clear site") {
    using namespace town;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2) { return 20.; });
    RoadNet net;
    net.roads.push_back({RoadKind::Highway,kHighwayWidth,0.,-1,false,{{-750,0},{0,0},{750,0}}});
    net.roads.push_back({RoadKind::Highway,kHighwayWidth,0.,-1,false,{{0,-750},{0,0},{0,750}}});
    addInterchanges(net,land);
    REQUIRE(net.viaducts.size()==1);
    REQUIRE(net.roads.size()==10);
    int approaches[4]{};
    for (const auto& r:net.roads) if (r.slip) {
        const auto a=r.pts.front(),b=r.pts.back();
        ++approaches[std::abs(a.x)>1 ? (a.x>0?0:1) : (a.y>0?2:3)];
        const auto exit=glm::normalize(r.pts[1]-a),merge=glm::normalize(b-r.pts[r.pts.size()-2]);
        const auto side=[](glm::dvec2 d) { return glm::dvec2(-d.y,d.x); };
        const auto outgoing=glm::normalize(a)*std::copysign(1.,glm::dot(a,exit));
        const auto incoming=glm::normalize(b)*std::copysign(1.,glm::dot(b,merge));
        CHECK(glm::dot(exit,side(outgoing))>0.);
        CHECK(glm::dot(merge,side(incoming))<0.);
    }
    for (int n:approaches) CHECK(n==2);
}

TEST_CASE("motorway: a short flat approach can still carry a full clearance bridge") {
    using namespace town;
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t, glm::dvec2) { return 20.; });
    RoadNet net;
    net.roads.push_back({RoadKind::Highway,kHighwayWidth,0.,-1,false,{{-177,0},{0,0},{560,0}}});
    net.roads.push_back({RoadKind::Arterial,10.,0.,-1,false,{{0,-450},{0,0},{0,490}}});
    net.roads.push_back({RoadKind::Collector,8.,0.,-1,false,{{560,0},{560,490},{0,490}}});
    addInterchanges(net,land);
    REQUIRE(net.viaducts.size()==1);
    const auto& bridge=net.viaducts.front();
    CHECK(bridge.ramp<kRampLength);
    CHECK(bridge.s0>24.);
    CHECK(bridge.rise>=kDeckDepth+kClearance);
    CHECK(1.25*bridge.rise/bridge.ramp<=.125);
}
