#pragma once

#include "gen/road_mesh.hpp"
#include "gen/props.hpp"
#include "gen/viaduct.hpp"
#include "mesh_checks.hpp"
#include "street_setback.hpp"
#include "traffic/lanes.hpp"
#include "urban_flyovers.hpp"

TEST_CASE("districts: a local arterial reserves its elevated run but still takes streets on either end") {
    using namespace town;
    RoadNet net;
    net.roads.push_back({RoadKind::Arterial,8.,0.,-1,false,{{0,100},{300,100},{800,100}}});
    auto& deck=net.viaducts.emplace_back();
    deck.road=0;
    deck.crossing=true;
    deck.s0=200.; deck.s1=600.; deck.a0=360.; deck.a1=440.;
    const StreetSetback guard(net,{400,100},800.);
    REQUIRE(guard.arterialDecks.size()==2);
    CHECK(guard.arterialDecks.front().a==glm::dvec2(200,100));
    CHECK(guard.arterialDecks.back().b==glm::dvec2(600,100));
    for (double x:{80.,700.}) CHECK(guard.clear({x,0.},{x,200.},5.,nullptr));
    for (double x:{185.,233.,290.,370.,430.,575.,601.}) CHECK_FALSE(guard.clear({x,0.},{x,200.},5.,nullptr));
    CHECK_FALSE(guard.clear({221.,118.},{240.,118.},5.,nullptr));
}

namespace {

void checkDeckMesh(const town::Plan& plan,const town::flyovers::Crossing& site) {
    const auto p=site.at;
    const auto cell=grid::cellAt(p.x,p.y);
    const auto origin=grid::cellOrigin(cell);
    const double road=town::roadHeight(plan.island(),p);
    for (int lod=0;lod<3;++lod) {
        CAPTURE(lod);
        std::vector<Vertex> mesh;
        gen::addRoads(mesh,plan,cell,lod,false);
        bool high=false,low=false;
        for (const auto& v:mesh) {
            if (v.material!=unsigned(Material::Asphalt) || glm::distance(origin+glm::dvec2(v.pos.x,v.pos.z),p)>18.) continue;
            high=high || v.pos.y>road+town::kClearance+.75;
            low=low || v.pos.y<road+1.;
        }
        CHECK(high);
        CHECK(low);
        mesh.clear();
        gen::addViaducts(mesh,plan,cell,lod);
        mesh_checks::checkValid(mesh,.84f);
    }

    // A lower kerb can pass alongside a diagonal pier. The curved arm
    // must clear the upper deck, even when the lamp base would fit.
    const auto& aboveRoad=plan.roads().roads[site.road];
    const auto nearby=plan.roadsNear(origin-88.,origin+grid::kCellSize+88.);
    std::vector<const town::Road*> roads;
    for (const auto& ref:nearby.roads) roads.push_back(ref.road);
    std::vector<gen::Plant> props;
    gen::placeProps(props,plan,cell,{},roads);
    for (const auto& lamp:props) {
        if (lamp.model!=gen::Model::Lantern) continue;
        const auto q=origin+glm::dvec2(lamp.pos.x,lamp.pos.z);
        if (glm::distance(q,p)>80.) continue;
        double d=1e6;
        for (std::size_t k=1;k<aboveRoad.pts.size();++k)
            d=std::min(d,town::segmentDistance(q,aboveRoad.pts[k-1],aboveRoad.pts[k]));
        const bool ownKerb=std::abs(d-aboveRoad.width*.5-.68)<.01;
        CHECK((ownKerb || d>aboveRoad.halfCorridor()+2.72));
    }

    // Use the ordinary streamed road view. No traffic turn connects
    // these two carriageways directly through the deck.
    const auto window=plan.roadsNear(p-42.,p+42.);
    const auto graph=traffic::buildLanes(plan,&window);
    int above=0,below=0;
    for (std::size_t id=0;id<graph.lanes.size();++id) {
        const auto& lane=graph.lanes[id];
        if (lane.link) continue;
        for (std::size_t j=1;j<lane.pts.size();++j) {
            const auto q=town::closestOnSegment(p,lane.pts[j-1],lane.pts[j]);
            if (glm::distance(q,p)>10.) continue;
            const auto level=graph.height(int(id),q);
            REQUIRE(level);
            if (lane.road==int(site.road)) above+=*level>road+town::kClearance;
            else below+=*level<road+1.;
            break;
        }
    }
    CHECK(above>=2);
    CHECK(below>=2);
    for (const auto& node:graph.nodes)
        if (glm::distance(node.pos,p)<8.) CHECK(node.degree<3);
}

void checkFlyover(const town::Plan& plan,const town::Viaduct& deck,const town::flyovers::Crossing& c) {
    using namespace town;
    const auto& road=plan.roads().roads[c.road];
    const interchange::Path line(road);
    REQUIRE(plan.roadHasAccess(c.road));
    REQUIRE(deck.piers.size()==2);
    REQUIRE(deck.s0<deck.a0);
    REQUIRE(deck.a0<deck.piers.front());
    REQUIRE(deck.piers.front()<c.arc);
    REQUIRE(deck.piers.back()>c.arc);
    REQUIRE(deck.piers.back()<deck.a1);
    REQUIRE(deck.a1<deck.s1);
    CHECK(deck.clearUnder(c.arc));
    CHECK_FALSE(atGrade(plan.roads(),c.road,c.at));
    for (double s:{deck.s0,deck.a0,deck.a1,deck.s1})
        CHECK(std::any_of(line.arc.begin(),line.arc.end(),[&](double v){return std::abs(v-s)<.01;}));
    const auto height=[&](double s) {
        return road.grade ? road.gradeAt(s) : deck.top(s,roadHeight(plan.island(),line.at(s)));
    };
    for (double s=deck.s0;s<=deck.s1;s+=2.) {
        const auto p=line.at(s);
        const double y=height(s);
        CHECK(std::abs(height(s+2.)-y)<.26);
        CHECK_FALSE(plan.waterReserved(p,9.));
        if (s<deck.a0 || s>deck.a1) continue;
        for (double f:{-.5,0.,.5}) {
            const auto q=p+interchange::right(line.dir(s))*road.width*f;
            CHECK(y-kDeckDepth>roadHeight(plan.island(),q)+kClearance);
        }
    }
    const auto surrounding=plan.roadsNear(c.at-325.,c.at+325.);
    unsigned seen=0;
    for (const auto& ref:surrounding.roads) {
        const auto& street=*ref.road;
        if (&street==&road) continue;
        for (std::size_t j=1;j<street.pts.size();++j) {
            const auto a=street.pts[j-1],b=street.pts[j];
            if (segmentDistance(c.at,a,b)>335.) continue;
            for (double s:deck.piers) for (double x:kPierColumns) {
                if (std::abs(x)+kColumnRadius>road.width*.5-1.) continue;
                const auto p=line.at(s)+interchange::right(line.dir(s))*x;
                CHECK(segmentDistance(p,a,b)>street.halfCorridor()+kColumnRadius+1.);
            }
            for (std::size_t k=1;k<line.arc.size();++k) {
                if (line.arc[k]<deck.s0 || line.arc[k-1]>deck.s1) continue;
                const auto hit=segmentCross(a,b,road.pts[k-1],road.pts[k]);
                if (!hit) continue;
                const double s=glm::mix(line.arc[k-1],line.arc[k],hit->y);
                if (!deck.over(s)) continue;
                CHECK(std::abs(s-c.arc)<6.);
                CHECK(deck.clearUnder(s));
                ++seen;
            }
        }
    }
    CHECK(seen>0);
}

} // namespace

TEST_CASE("districts: industrial and commercial flyovers carry both street levels and keep the ramps clear" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42).front());
    int works=0,business=0,arterials=0,motorways=0;
    for (const auto& deck:plan.roads().viaducts) {
        const auto c=flyovers::crossing(plan,deck);
        if (!c) continue;
        CAPTURE(deck.road);
        CAPTURE(deck.s0);
        const auto& road=plan.roads().roads[deck.road];
        if (plan.metro().district(c->at)==District::Industrial) ++works;
        else ++business;
        checkFlyover(plan,deck,*c);
        if (road.kind==RoadKind::Highway) {
            if (!motorways++) checkDeckMesh(plan,*c);
        } else if (!arterials++) checkDeckMesh(plan,*c);
    }
    MESSAGE(works," industrial flyovers, ",business," business flyovers, including ",arterials,
            " arterial and ",motorways," motorway decks");
    CHECK(works>=2);
    CHECK(business>=5);
    CHECK(arterials>=1);
    CHECK(motorways>=7);
}
