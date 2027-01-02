#pragma once

#include "country_market.hpp"
#include "start_region.hpp"
#include "gen/cell.hpp"
#include "gen/interior.hpp"
#include "gen/public_space.hpp"
#include "road_components.hpp"
#include "shared_plan.hpp"
#include <doctest.h>

// Walk only published road endpoints. A crossing without a junction, a
// ticket machine, a path through the woods and a second cul-de-sac are
// all insufficient to prove that the household has a way out.
TEST_CASE("country roads: streamed villages have a drivable exit or an occupied landing site" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    town::RoadComponents permanent(plan.roads());
    using Point=glm::dvec2;
    const auto prove=[&](Point start) {
        std::vector<std::pair<Point,int>> queue{{start,0}};
        town::JunctionSet visited{town::JunctionKey(start)};
        bool rescue=false;
        for (std::size_t n=0;n<queue.size();++n) {
            const auto [p,depth]=queue[n];
            if (const auto gate=permanent.rootAt(p);gate && plan.roadHasAccess(*gate)) return 1;
            if (const auto pad=plan.countryPad(town::layoutAt(p));pad && pad->entry==p) rescue=true;
            if (depth>=14) continue;
            const auto local=plan.countryRoads(p-.1,p+.1);
            for (const auto& ref:local.roads) {
                const auto& r=*ref.road;
                if (r.deadEnd || (r.pts.front()!=p && r.pts.back()!=p)) continue;
                const auto q=r.pts.front()==p?r.pts.back():r.pts.front();
                if (visited.insert(town::JunctionKey(q)).second) queue.emplace_back(q,depth+1);
            }
        }
        return rescue?2:0;
    };
    const auto& land=plan.island();
    int roads=0,pads=0;
    for (double offset:{215000.,-550000.}) {
        const auto centre=town::layoutAt(land.mainCentre()-offset*land.beachDir());
        for (int z=-6;z<=6;++z) for (int x=-6;x<=6;++x) {
            const auto tile=plan.countryVillage(centre+glm::ivec2(x,z));
            if (!tile) continue;
            REQUIRE_FALSE(tile->hoods.empty());
            const auto at=tile->hoods.front().centre;
            const int exit=prove(at);
            CAPTURE(at.x);
            CAPTURE(at.y);
            CHECK(exit!=0);
            if (town::marketVillage(*tile)) {
                CHECK(exit==1);
                const auto* market=town::marketPlot(*tile);
                REQUIRE(market);
                int cottages=0;
                for (const auto& plot:tile->plots) {
                    if (&plot==market) continue;
                    const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
                    const auto origin=grid::cellOrigin(cell);
                    for (const auto& p:gen::planCell(plan,cell)) {
                        if (glm::distance(origin+Point(p.centre),plot.centre)>.01) continue;
                        ++cottages;
                        CHECK(p.cottage);
                        CHECK_FALSE(p.riverside);
                        const auto house=gen::interiorPlan(p,origin);
                        REQUIRE(house);
                        REQUIRE(house->floors.size()==1);
                        CHECK_FALSE(house->stairs);
                        const auto rooms=gen::interiorLayout(*house,0).rooms.size();
                        CHECK(rooms>=2);
                        CHECK(rooms<=5);
                    }
                }
                CHECK(cottages>=2);
            }
            if (exit==2) {
                CHECK(tile->plots.size()<15);
                const auto own=plan.countryPad(town::layoutAt(at));
                REQUIRE(own);
                CHECK(own->entry==at);
            }
            roads+=exit==1;
            pads+=exit==2;
        }
    }
    MESSAGE(roads," villages joined to the primary road network, ",pads," with remote air access");
    CHECK(roads>6);
    CHECK(roads>pads);
}

TEST_CASE("country markets keep the surveyed loop and favour dirt over asphalt") {
    terrain::Island land(42);
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 92.;});
    int dirt=0,paved=0,unchanged=0;
    const std::vector<glm::dvec2> route{{-100.,0.},{0.,0.},{100.,0.}};
    for (int i=0;i<384;++i) {
        town::LayoutTile tile;
        tile.cell={i,87};
        tile.hoods.emplace_back().village=true;
        auto& street=tile.streets.roads.emplace_back(town::RoadKind::Street,7.,1.35,-1,false,route);
        for (double x:{-70.,-42.,-14.,14.,42.,70.}) {
            auto& p=tile.plots.emplace_back();
            p.size={23.,26.};
            p.verge=2.8f;
            p.centre={x,-13.-street.halfCorridor()-p.verge};
        }
        town::planCountryMarket(tile,land);
        CHECK(street.pts==route);
        if (!town::marketVillage(tile)) {
            ++unchanged;
            CHECK_FALSE(town::marketPlot(tile));
            CHECK(street.sidewalk==1.35);
            continue;
        }
        const auto* market=town::marketPlot(tile);
        REQUIRE(market);
        CHECK(street.sidewalk==0.);
        CHECK(street.width>5.);
        for (const auto& lot:tile.plots)
            CHECK(std::abs(lot.centre.y+lot.size.y*.5+lot.verge+street.halfCorridor())<.0001);
        if (dirt+paved==0) {
            for (bool collision:{false,true}) {
                std::vector<Vertex> mesh;
                MeshBuilder builder(mesh);
                gen::addPublicSpace(builder,land,*market,{},0,collision);
                CHECK(std::any_of(mesh.begin(),mesh.end(),[](auto& v){
                    return v.material==std::uint32_t(Material::DirtTrack);
                }));
                CHECK(std::any_of(mesh.begin(),mesh.end(),[](auto& v){return v.pos.y>94.f;}));
            }
        }
        if (street.dirt) ++dirt;
        else ++paved;
    }
    CHECK(unchanged>dirt+paved);
    CHECK(dirt>2*paved);
    CHECK(paved>0);
}

TEST_CASE("country roads: all three stream gallery villages keep homes on rounded bends") {
    const auto& plan=planOf(town::startRegion(42,0,{},false,"river-village"));
    using Point=glm::dvec2;
    for (const auto p:{Point(-3752600.6,3875324.3),Point(-3881522.4,3959945.7),Point(-3845760.9,4230020.)}) {
        const auto village=plan.countryVillage(town::layoutAt(p));
        REQUIRE(village);
        CHECK(village->plots.size()>=6);
        std::vector<Point> arms;
        const auto local=plan.countryRoads(p-1.,p+1.);
        for (const auto& ref:local.roads) {
            const auto& pts=ref.road->pts;
            const bool start=glm::distance(p,pts.front())<.2;
            if (!start && glm::distance(p,pts.back())>=.2) continue;
            arms.push_back(glm::normalize(start ? pts[1]-pts.front() : pts[pts.size()-2]-pts.back()));
            for (std::size_t k=1;k+1<pts.size();++k) {
                if (glm::distance(pts[k],p)>450.) continue;
                const auto a=glm::normalize(pts[k]-pts[k-1]),b=glm::normalize(pts[k+1]-pts[k]);
                CHECK(glm::dot(a,b)>std::cos(glm::radians(8.)));
            }
        }
        REQUIRE(arms.size()>=2);
        if (arms.size()==2) CHECK(glm::dot(arms.front(),arms.back())<-.92);
    }
}
