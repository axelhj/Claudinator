#include "district_streets.hpp"
#include "district_junctions.hpp"
#include "district_links.hpp"
#include "district_backlane.hpp"
#include "district_composition.hpp"
#include "district_density_checks.hpp"
#include "district_home_sizes.hpp"
#include "gen/cell.hpp"
#include "historic_quarter.hpp"
#include "road_components.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <cmath>

namespace {

template<class Check>
void districtBuildings(const town::Plan& plan,glm::ivec2 cell,Check check) {
    constexpr int n=town::kCellsPerLayoutSide;
    for (int z=0;z<n;++z) for (int x=0;x<n;++x) {
        const grid::CellCoord key{cell.x*n+x,cell.y*n+z};
        const auto origin=grid::cellOrigin(key);
        for (const auto& p:gen::planCell(plan,key))
            if (p.plot<-1) check(p,origin);
    }
}

}

TEST_CASE("districts: compact jungle markets and villages stay low rise at ports and inland" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42)[town::kJungleRegion]);
    const auto& metro=plan.metro();
    REQUIRE(plan.island().jungle());
    REQUIRE(metro.metros().size()>3);
    CHECK(metro.districts().size()<=4*metro.metros().size());
    for (const auto& route:metro.roads()) CHECK(route.kind==town::MetroRoadKind::Arterial);
    for (const auto& town:plan.towns()) CHECK(town.population<=18000);
    int active=0,homes=0,shops=0;
    for (const auto& city:metro.metros()) {
        CHECK(city.radius<1000.);
        CHECK(city.population<=18000);
        CHECK(city.centres.size()==1);
        const auto cell=town::layoutAt(city.centre);
        const auto tile=plan.layout(cell);
        REQUIRE(tile);
        if (tile->plots.empty()) continue;
        ++active;
        districtBuildings(plan,cell,[&](const gen::Placement& p,glm::dvec2) {
            CHECK(p.type!=gen::BuildingType::HighRise);
            CHECK(p.rowFloors<=3);
            CHECK_FALSE(p.apartments);
            if (p.rowFloors) {
                ++shops;
                CHECK(p.model().office.facade.floors==int(p.rowFloors));
            }
            if (p.type==gen::BuildingType::Villa || p.type==gen::BuildingType::Victorian) ++homes;
        });
    }
    MESSAGE("compact centres ",active,", houses ",homes,", shop houses ",shops);
    CHECK(active>=4);
    CHECK(homes>shops);
    CHECK(shops>30);
}

namespace {

std::vector<town::Neighbourhood> dryDistrict(std::uint64_t salt) {
    using namespace town;
    std::vector<Neighbourhood> hoods(1);
    hoods[0].centre={-32000.,-32000.};
    for (int i=0;i<16;++i) {
        auto& h=hoods.emplace_back();
        h.centre=blocks::kPitch*glm::dvec2(i%4+.5,i/4+.5);
        h.zone=grid::Zone::Downtown;
        h.oldTown=historicBlocks(salt,true,i%4,i/4);
    }
    return hoods;
}

#include "district_borough.hpp"
#include "district_blocks.hpp"

TEST_CASE("districts: merged lots span former streets and one in five blocks has angled sides") { checkDistrictBlocks(); }

void verifyExits(const town::Plan& plan,const town::LayoutTile& tile) {
    using namespace town;
    const auto& roads=tile.streets.roads;
    const glm::dvec2 lo=glm::dvec2(tile.cell)*kLayoutSize;
    RoadComponents links(tile.streets);
    std::vector<bool> exits(roads.size()),active(roads.size());
    for (std::size_t i=0;i<roads.size();++i) {
        const auto root=links.root(i);
        const auto& r=roads[i];
        if (r.hood>0) {
            const auto& h=tile.hoods[r.hood];
            if (h.districtGroup || h.polygonSides) active[root]=true;
        } else if (r.kind!=RoadKind::Collector) exits[root]=true;
        for (auto p:r.pts) {
            const auto d=p-lo;
            if (std::min(d.x,d.y)<=.01 || std::max(d.x,d.y)>=kLayoutSize-.01) exits[root]=true;
        }
    }
    const auto& net=plan.roads();
    for (std::size_t i=0;i<roads.size();++i) {
        const auto root=links.root(i);
        if (!active[root] || exits[root]) continue;
        for (std::size_t j=0;j<net.roads.size() && !exits[root];++j) {
            if (!net.near(j,layoutCentre(tile.cell),kLayoutSize*.5+1.)) continue;
            const auto& road=net.roads[j];
            if (road.slip || road.highwayRoute()) continue;
            for (auto p:roads[i].pts)
                for (std::size_t k=1;k<road.pts.size();++k)
                    if (segmentDistance(p,road.pts[k-1],road.pts[k])<.01 && atGrade(net,j,p)) exits[root]=true;
        }
    }
    for (std::size_t i=0;i<roads.size();++i) if (active[i]) {
        CAPTURE(tile.cell.x); CAPTURE(tile.cell.y); CAPTURE(i);
        CHECK(bool(exits[i]));
    }
}

}

TEST_CASE("districts: about three fifths of buildable grids group together, preserving independent blocks") {
    using namespace town;
    int joined=0,large=0;
    for (unsigned salt=0;salt<500;++salt) {
        auto hoods=dryDistrict(salt);
        const blocks::Groups district({0,0},hoods,District::Downtown,true,salt);
        for (const auto& g:district.groups) {
            unsigned found=1u<<std::countr_zero(g.slots);
            while (unsigned next=blocks::adjacent(found)&g.slots&~found) found|=next;
            CHECK(found==g.slots);
            CHECK(std::popcount(g.slots)>1);
            large+=g.largeQuarter();
            blocks::eachSlot(g.slots,[&](int i) {
                const auto& h=hoods[district.owners[i]];
                CHECK(h.districtGroup>0);
                CHECK(h.oldTown==g.historic);
                CHECK(h.angle==g.angle);
                ++joined;
            });
        }
    }
    const double ratio=joined/(500.*16.);
    MESSAGE("joined ",ratio,", exceptional old quarters ",large,"/500");
    CHECK(ratio>.55);
    CHECK(ratio<.65);
    CHECK(large>30);
    CHECK(large<135);
}

TEST_CASE("districts: a shared border keeps its two addresses but loses the internal green belt") {
    using namespace town;
    terrain::Island land(42);
    land.setPlanet();
    land.setGroundProfile([](std::uint64_t,glm::dvec2){return 21.;});
    auto hoods=dryDistrict(11);
    const auto mid=(hoods[5].centre+hoods[6].centre)*.5;
    CHECK(hoodAt(land,hoods,mid).green);
    hoods[5].districtGroup=hoods[6].districtGroup=1;
    for (const double sign:{-1.,1.}) {
        const auto owner=hoodAt(land,hoods,mid+glm::dvec2(sign,0));
        CHECK_FALSE(owner.green);
        CHECK(owner.hood==(sign>0 ? 6 : 5));
    }
    CHECK(hoodAt(land,hoods,(hoods[6].centre+hoods[7].centre)*.5).green);
}

TEST_CASE("districts: a 15 by 15 historic street plan has a connected, shared lattice of intersections") {
    using namespace town;
    const Plan plan(planet(42).front(),Showcase::Industry);
    const StreetSetback setback(plan.roads(),{},kLayoutSize);
    auto hoods=dryDistrict(11);
    for (int id:{6,7,10,11}) hoods[id].districtGroup=1;
    const blocks::Survey survey{plan,setback,nullptr,{},hoods};
    const blocks::Group old{.slots=0x0660,.historic=true,.centre={1024.,1024.},.angle=.013,.seed=77};
    const auto style=blocks::section(District::Downtown,old);
    const blocks::Lattice grid(old,survey,style,1);
    CHECK(grid.width==15);
    CHECK(grid.height==15);
    RoadNet net;
    net.roads=grid.streets(style,0);
    REQUIRE(net.roads.size()>=30);
    RoadComponents components(net);
    int edges=0,across=0;
    const auto root=components.root(0);
    for (std::size_t i=0;i<net.roads.size();++i) {
        const auto& road=net.roads[i];
        CHECK(components.root(i)==root);
        CHECK(road.width<6.);
        CHECK(road.sidewalk>=1.4);
        for (std::size_t k=1;k<road.pts.size();++k) {
            const auto a=road.pts[k-1],b=road.pts[k];
            ++edges;
            across+=int(glm::ivec2(a/512.)!=glm::ivec2(b/512.));
            CHECK(glm::distance(a,b)>52.);
        }
    }
    MESSAGE("historic streets ",edges," segments, ",across," internal boundaries crossed");
    CHECK(edges>=395);
    CHECK(across>=26);
}

TEST_CASE("districts: occupied mainland grids join across former boundaries and stay usable on slopes" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42).front());
    const auto& land=plan.island();
    int sampled=0,total=0,joined=0,hilly=0,across=0,plots=0,large=0,uplands=0;
    double relief=0.,length=0.,connected=0.;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(layoutAt(city.centre));
        REQUIRE(tile);
        const auto& hoods=tile->hoods;
        if (hoods.size()<5 || tile->plots.empty()) continue;
        ++sampled;
        verifyExits(plan,*tile);
        uplands+=int(land.height(city.centre)>225. && tile->plots.size()>450);
        std::array<int,17> heritage{};
        total+=int(hoods.size())-1;
        for (const auto& hood:hoods) {
            if (!hood.districtGroup) continue;
            ++joined;
            if (hood.oldTown) ++heritage[hood.districtGroup];
        }
        large+=int(*std::max_element(heritage.begin(),heritage.end())>=4);
        double h0=1.e7,h1=-1.e7;
        for (const auto& p:tile->plots) {
            if (!hoods[p.hood].districtGroup) continue;
            ++plots;
            const auto y=land.ground(p.centre);
            h0=std::min(h0,y); h1=std::max(h1,y);
        }
        if (h1>h0) {
            relief=std::max(relief,h1-h0);
            hilly+=int(h1-h0>30.);
        }
        const auto& net=tile->streets;
        RoadComponents network(net);
        std::vector<double> lengths(net.roads.size());
        for (std::size_t i=0;i<net.roads.size();++i) {
            const auto& r=net.roads[i];
            if (r.hood<=0 || !hoods[r.hood].districtGroup) continue;
            for (std::size_t k=1;k<r.pts.size();++k) {
                const auto a=r.pts[k-1],b=r.pts[k];
                const auto d=glm::distance(a,b);
                lengths[network.root(i)]+=d;
                length+=d;
                const auto mid=(a+b)*.5;
                CHECK_FALSE(plan.onAirfield(mid,3.));
                CHECK_FALSE(plan.waterReserved(mid));
                CHECK_FALSE(plan.nearRail(mid,4.));
                if (glm::floor(a/blocks::kPitch)!=glm::floor(b/blocks::kPitch)) ++across;
            }
        }
        if (!lengths.empty()) connected+=*std::max_element(lengths.begin(),lengths.end());
    }
    REQUIRE(sampled>=8);
    REQUIRE(length>0.);
    MESSAGE(sampled," cores, grouped ",joined,"/",total,", merged street length ",length*.001,
            " km, on largest components ",connected/length,", internal border crossings ",across,
            ", hilly ",hilly,", occupied uplands ",uplands,", peak vertical range ",relief,", extensive old quarters ",large);
    CHECK(joined>.47*total);
    CHECK(joined<.71*total);
    CHECK(across>sampled*18);
    CHECK(plots>sampled*450);
    CHECK(connected>.84*length);
    CHECK(hilly>=4);
    CHECK(uplands>=2);
    CHECK(relief>55.);
    CHECK(large>=1);
    CHECK(large*2<sampled);
}

TEST_CASE("districts: broad urban lakes have dry margins, nearby homes and clear transport corridors" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42).front());
    int basins=0,nearby=0,occupied=0;
    for (const auto& lake:plan.island().ponds().all()) {
        if (!lake.urban || lake.half.x<180.) continue;
        ++basins;
        const auto key=layoutAt(lake.centre);
        REQUIRE(districtBasin(plan,key)==&lake);
        CHECK(plan.island().lakeDepth(lake.centre)==doctest::Approx(lake.depth));
        CHECK_FALSE(plan.onAirfield(lake.centre,lake.reach()));
        CHECK_FALSE(plan.onHarbour(lake.centre,lake.reach()));
        const auto tile=plan.layout(key);
        REQUIRE(tile);
        int homes=0;
        for (const auto& lot:tile->plots) {
            const auto margin=glm::distance(lot.centre,lake.centre)-glm::length(lot.size)*.5-lake.reach();
            CHECK(margin>=0.);
            if (margin<220. && !lot.park && lot.site==PublicSite::None) ++homes;
        }
        nearby+=homes;
        occupied+=homes>20;
        for (const auto& road:tile->streets.roads)
            for (std::size_t k=1;k<road.pts.size();++k)
                CHECK(segmentDistance(lake.centre,road.pts[k-1],road.pts[k])>lake.reach()+road.halfCorridor());
    }
    MESSAGE(basins," large urban lakes in ",plan.metro().metros().size()," cities, plots along banks ",nearby);
    CHECK(basins>=4);
    CHECK(std::size_t(basins)<plan.metro().metros().size());
    CHECK(nearby>basins*60);
    CHECK(occupied*2>basins);
}

TEST_CASE("districts: the desert combines white courtyard streets and occupied modern city centres" * doctest::test_suite("full")) {
    using namespace town;
    const auto& plan=planOf(planet(42)[kDesertRegion]);
    int centres=0,buildings=0,houses=0,modern=0,towers=0;
    for (const auto& city:plan.metro().metros()) {
        const auto key=layoutAt(city.centre);
        const auto tile=plan.layout(key);
        REQUIRE(tile);
        if (tile->plots.size()<450) continue;
        ++centres;
        districtBuildings(plan,key,[&](const gen::Placement& p,glm::dvec2) {
            ++buildings;
            modern+=p.type==gen::BuildingType::Office || p.type==gen::BuildingType::Loft;
            towers+=p.type==gen::BuildingType::HighRise;
            if (!p.desert) return;
            ++houses;
            CHECK(p.type==gen::BuildingType::Villa);
            CHECK(p.walk.width>0);
            CHECK(p.base-p.footing<gen::kMaxPadDrop+.61f);
        });
        if (centres>=5) break;
    }
    MESSAGE("desert cores ",centres,", ",buildings," buildings, old streets ",houses,", offices and lofts ",modern,", towers ",towers);
    REQUIRE(centres>=3);
    CHECK(buildings>centres*600);
    CHECK(houses>90);
    CHECK(modern>500);
    CHECK(towers>45);
}

#include "district_corners.hpp"
#include "district_gardens.hpp"
#include "district_flyovers.hpp"
#include "district_parcels.hpp"
#include "district_sites.hpp"
#include "district_services.hpp"
#include "district_walks.hpp"
#include "district_market.hpp"
#include "district_mews.hpp"
#include "district_cover.hpp"
#include "district_provinces.hpp"

TEST_CASE("districts: a duplicated collector run is removed without losing either exit") {
    using namespace town;
    RoadNet net;
    net.roads.push_back({RoadKind::Collector,9.,2.,-1,false,{{0,0},{80,0},{160,0}}});
    net.roads.push_back({RoadKind::Street,7.,1.5,2,true,{{160,-74},{160,0},{80,0},{80,113}}});
    net.roads.push_back({RoadKind::Collector,8.,2.,-1,false,{{43,97},{43,-93}}});
    CHECK(blocks::meetsNeighbourhood(net,2,0,2)==false);
    net.roads[2].pts={{103,97},{103,-93}};
    CHECK(blocks::meetsNeighbourhood(net,2,0,2));
    blocks::uniqueStreetRuns(net);
    REQUIRE(net.roads.size()==4);
    CHECK(net.roads[0].pts.size()==3);
    CHECK(net.roads[1].pts.size()==2);
    CHECK(net.roads[2].pts.size()==2);
    CHECK_FALSE(net.roads[1].deadEnd);
    CHECK(net.roads[2].deadEnd);
    CHECK(net.roads[2].pts.back()==glm::dvec2(80,113));
    RoadComponents graph(net);
    CHECK(graph.root(1)==graph.root(0));
    CHECK(graph.root(2)==graph.root(0));
}
