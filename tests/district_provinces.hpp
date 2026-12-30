#pragma once

#include "gen/city_ground.hpp"
#include "parking_sites.hpp"
#include "province_survey.hpp"
#include "province_towns.hpp"

#include <array>
#include <map>
#include <set>
#include <tuple>

namespace district_proofs {

using Point=glm::dvec2;
using Spot=std::pair<double,double>;
using Key=town::province::Key;
using Signature=std::tuple<Point,Point,Point,std::uint64_t,grid::Zone,town::ParkingUse,town::PublicSite,
                           bool,bool,bool,bool,std::uint8_t,std::uint8_t>;

inline Signature identity(const town::Plot& p) {
    return {p.centre,p.front,p.size,p.seed,p.zone,p.parking,p.site,p.civic,p.square,p.news,p.park,
            std::uint8_t(p.outline.shape),std::uint8_t(p.outline.tilt)};
}

struct Block {
    std::vector<Point> streets;
    std::vector<Signature> lots;
};

struct Survey {
    std::map<Spot,Block> centres;
    std::map<Spot,town::Showroom> dealers;
};

// Rebuild the same province alone, then reverse both the towns and the
// regions. Compare world positions, road endpoints and actual lot choices.
// Indices in the containing plan are deliberately not part of the identity.
inline void reordered(const town::Plan& plan) {
    using namespace town;
    const auto key=plan.frame().province;
    auto land=province::terrainBase(plan.frame());
    const auto build=[&](std::vector<province::Sketch> regions) {
        MetroLayout layout;
        RoadNet net;
        std::vector<Neighbourhood> hoods;
        std::vector<Town> towns;
        std::vector<Plot> plots;
        province::buildTowns(plan,regions,layout,net,hoods,towns,plots);
        RoadComponents network(net);
        std::map<std::uint64_t,Block> centres;
        for (auto& area:regions) if (area.key==key) for (auto& place:area.settlements) {
            CAPTURE(place.id);
            REQUIRE(place.town>=0);
            const auto& t=towns.at(std::size_t(place.town));
            CHECK(t.centre==place.centre);
            CHECK(t.population==place.population);
            CHECK(t.village==(place.population<3000));
            const auto gate=network.rootAt(place.anchor);
            REQUIRE(gate);
            auto& block=centres[place.id];
            block.streets.push_back(place.anchor);
            for (std::size_t i=0;i<net.roads.size();++i) if (net.roads[i].town==place.town) {
                CHECK(network.root(i)==*gate);
                for (auto p:net.roads[i].pts) block.streets.push_back(p);
            }
            for (const auto& p:plots)
                if (hoods[p.hood].town==place.town) block.lots.push_back(identity(p));
            if (!t.village) CHECK_FALSE(block.lots.empty());
        }
        return centres;
    };
    auto region=province::survey(land,key);
    const auto one=build({region});
    REQUIRE(one.size()>3);
    std::reverse(region.settlements.begin(),region.settlements.end());
    const auto many=build({province::survey(land,key+Key(1,0)),region,province::survey(land,key-Key(1,0))});
    REQUIRE(many.size()==one.size());
    for (const auto& [id,block]:one) {
        REQUIRE(many.contains(id));
        CHECK(many.at(id).lots==block.lots);
        CHECK(many.at(id).streets==block.streets);
    }
}

inline void civicRoute(const town::Plan& plan,const town::Plot& p) {
    auto streets=plan.roadsNear(p.centre-85.,p.centre+85.);
    double distance=1e9;
    const auto edge=p.centre+p.front*p.size.y*.5;
    for (const auto& ref:streets.roads) {
        const auto& r=*ref.road;
        CHECK(town::footprintClearOfRoad(p.centre,p.front,p.size*.5,r));
        if (r.sidewalk<1.) continue;
        for (std::size_t k=1;k<r.pts.size();++k)
            distance=std::min(distance,town::segmentDistance(edge,r.pts[k-1],r.pts[k])-r.halfCorridor());
    }
    CHECK(distance>.1);
    CHECK(distance<9.);
}

inline bool workplace(const town::Neighbourhood& h) {
    return h.zone==grid::Zone::Office || h.zone==grid::Zone::Industrial;
}

inline void occupied(const town::Plan& plan) {
    using namespace town;
    std::set<std::pair<int,int>> cells;
    std::set<int> used;
    int offices=0,factories=0,greens=0,services=0,halls=0;
    for (const auto& p:plan.plots()) {
        const auto& h=plan.hoods()[p.hood];
        if (!p.civic && !workplace(h)) continue;
        auto c=grid::cellAt(p.centre.x,p.centre.y);
        cells.emplace(c.x,c.z);
        greens+=p.site==PublicSite::Garden;
    }
    for (auto [x,z]:cells) for (const auto& b:gen::planCell(plan,{x,z})) {
        if (b.plot<0) continue;
        const auto& p=plan.plots()[b.plot];
        if (p.civic) {
            CHECK(b.type==gen::BuildingType::Civic);
            ++halls;
        }
        if (!workplace(plan.hoods()[p.hood])) continue;
        CHECK_FALSE(b.fuel);
        CHECK(used.insert(b.plot).second);
        const auto centre=plan.hoods()[p.hood].centre;
        services+=glm::distance(p.centre,centre)>300.;
        offices+=b.type==gen::BuildingType::Office;
        factories+=b.type==gen::BuildingType::Warehouse;
    }
    const auto markets=std::count_if(plan.towns().begin(),plan.towns().end(),[](const auto& t){return !t.village;});
    CHECK(halls==markets);
    CHECK(greens>5);
    CHECK(offices>150);
    CHECK(factories>80);
    CHECK(services>30);
    CHECK(plan.studios().size()>=std::size_t(markets)/2);
}

// Save the common six provinces in turn so both large plans do not have
// to coexist. In seed 50 a large town changes its numerical index to 0.
inline Survey overlap(town::RegionFrame frame,Key first,bool inspect) {
    using namespace town;
    const Plan plan(frame);
    if (inspect) {
        reordered(plan);
        occupied(plan);
        int decks=0;
        for (const auto& deck:plan.roads().viaducts) {
            const auto c=flyovers::crossing(plan,deck);
            if (!c) continue;
            CAPTURE(c->road);
            CAPTURE(c->arc);
            checkFlyover(plan,deck,*c);
            if (!decks++) checkDeckMesh(plan,*c);
        }
        CHECK(decks>=2);
    }
    Survey snapshot;
    int villages=0,markets=0;
    const auto common=[&](Point p) {
        const auto d=province::cell(p)-first;
        return d.x>=0 && d.x<=1 && std::abs(d.y)<=1;
    };
    for (int i=0;i<int(plan.towns().size());++i) {
        const auto& t=plan.towns()[i];
        if (!common(t.centre)) continue;
        CAPTURE(i);
        auto& block=snapshot.centres[{t.centre.x,t.centre.y}];
        const auto layout=plan.layout(layoutAt(t.centre));
        REQUIRE(layout);
        for (const auto& r:layout->streets.roads)
            block.streets.insert(block.streets.end(),r.pts.begin(),r.pts.end());
        for (const auto& p:layout->plots) block.lots.push_back(identity(p));
        if (t.village) {
            ++villages;
            CHECK(plan.villageAt(layout->cell)==t.firstHood);
            RoadComponents roads(layout->streets);
            CHECK(roads.rootAt(t.villageEntry).has_value());
            REQUIRE_FALSE(layout->plots.empty());
            if (!inspect) continue;
            bool house=false;
            for (const auto& p:layout->plots) {
                auto c=grid::cellAt(p.centre.x,p.centre.y);
                for (const auto& b:gen::planCell(plan,c))
                    if (b.plot<-1 && b.type!=gen::BuildingType::Shed) house=true;
                if (house) break;
            }
            CHECK(house);
        } else {
            ++markets;
            int halls=0,squares=0;
            for (const auto& p:plan.plots()) if (plan.hoods()[p.hood].town==i) {
                block.lots.push_back(identity(p));
                if (p.civic || p.square) civicRoute(plan,p);
                halls+=p.civic;
                squares+=p.square;
            }
            CHECK(halls==1);
            CHECK(squares==1);
        }
    }
    CHECK(villages>25);
    CHECK(markets>6);
    std::set<Showroom> stock;
    for (const auto& site:plan.showrooms()) {
        stock.insert(site.kind);
        if (!common(site.plot)) continue;
        snapshot.dealers.emplace(Spot(site.plot.x,site.plot.y),site.kind);
        const auto placements=gen::planCell(plan,site.cell());
        CHECK(std::count_if(placements.begin(),placements.end(),[&](const auto& b){return b.showroom==site.kind;})==1);
    }
    CHECK(stock.size()==4);
    CHECK(snapshot.dealers.size()>5);
    return snapshot;
}

} // namespace district_proofs

TEST_CASE("provinces: a moving window retains streets, market halls, estates and dealership stock" *
          doctest::test_suite("full")) {
    using namespace town::province;
    const auto f=startingWindow(town::planet(50).front());
    const auto a=district_proofs::overlap(f,f.province,true);
    const auto b=district_proofs::overlap(window(f,f.province+Key(1,0)),f.province,false);
    CHECK(a.dealers==b.dealers);
    REQUIRE(a.centres.size()==b.centres.size());
    for (const auto& [centre,block]:a.centres) {
        CAPTURE(centre.first);
        CAPTURE(centre.second);
        REQUIRE(b.centres.contains(centre));
        CHECK(block.streets==b.centres.at(centre).streets);
        CHECK(block.lots==b.centres.at(centre).lots);
    }
}
