#include "boulevards.hpp"
#include "gen/cell.hpp"
#include "gen/square.hpp"
#include "gen/public_space.hpp"
#include "mesh_checks.hpp"
#include "historic_details.hpp"
#include "historic_paving.hpp"
#include "historic_shops.hpp"
#include "gen/city_ground.hpp"
#include "parking_sites.hpp"
#include "shared_plan.hpp"
#include "planted_fronts.hpp"
#include <doctest.h>
#include <set>

TEST_CASE("urban frontage respects hamlets, open suburbs and the limits of small centres") {
    town::Neighbourhood neighbourhood;
    neighbourhood.reach=360.;
    CHECK_FALSE(town::inUrbanCore(neighbourhood,{0.,0.}));
    neighbourhood.centreReach=128.;
    CHECK(town::inUrbanCore(neighbourhood,{20.,30.}));
    CHECK_FALSE(town::inUrbanCore(neighbourhood,{180.,0.}));
    CHECK(town::streetStoreys(neighbourhood,4,0,true)==4);
    neighbourhood.zone=grid::Zone::Downtown;
    neighbourhood.village=true;
    CHECK_FALSE(town::inUrbanCore(neighbourhood,{0.,0.}));
    neighbourhood.village=false;
    neighbourhood.suburb=true;
    CHECK_FALSE(town::inUrbanCore(neighbourhood,{0.,0.}));
    neighbourhood.suburb=false;
    std::set<int> heights;
    for (unsigned street=0;street<20;++street) for (unsigned house=0;house<30;++house) {
        const int n=town::streetStoreys(neighbourhood,street,house,!house);
        heights.insert(n);
        CHECK(std::abs(n-town::streetStoreys(neighbourhood,street,1,false))<=1);
    }
    const std::set<int> expected{4,5,6,7,8,9};
    CHECK(heights==expected);
}

TEST_CASE("urban frontage adds aligned addresses without changing public spaces or rural settlement" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42).front());
    std::set<std::uint64_t> ids;
    int checked=0, consecutive=0,longest=0;
    const town::Plot* previous=nullptr;
    for (const auto& plot:plan.plots()) {
        if (!plot.rowFloors) continue;
        REQUIRE(plot.hood>=0);
        const auto& h=plan.hoods().at(std::size_t(plot.hood));
        CHECK_FALSE(h.village);
        CHECK_FALSE(h.suburb);
        CHECK(town::inUrbanCore(h,plot.centre));
        CHECK(plot.site==town::PublicSite::None);
        CHECK_FALSE(plot.square);
        CHECK_FALSE(plot.civic);
        CHECK(plot.parking==town::ParkingUse::None);
        CHECK(plot.size.x>=9.49);
        CHECK(plot.size.y>=10.59);
        CHECK(ids.insert(plot.seed).second);
        const bool shared=previous && previous->hood==plot.hood &&
            glm::dot(previous->front,plot.front)>.999999 &&
            std::min(glm::distance(previous->corner(2),plot.corner(3)),
                     glm::distance(previous->corner(3),plot.corner(2)))<.001;
        consecutive=shared ? consecutive+1 : 1;
        longest=std::max(longest,consecutive);
        previous=&plot;
        if (++checked<100) CHECK(town::plotClearOfRoads(plot,plan.roads()));
    }
    CHECK(checked>80);
    CHECK(longest>=4);
    int built=0,stone=0,shops=0;
    const auto start=plan.startCentre();
    const auto centre=grid::cellAt(start.x,start.y);
    for(int dx=-1;dx<=1;++dx) for(int dz=-1;dz<=1;++dz) {
        const grid::CellCoord cell{centre.x+dx,centre.z+dz};
        const auto buildings=gen::planCell(plan,cell);
        for(const auto& b:buildings) {
            if(!b.rowFloors) continue;
            const auto model=b.model();
            REQUIRE(model.type==gen::BuildingType::Loft);
            CHECK(model.office.facade.floors==b.rowFloors);
            CHECK(b.rowFloors>=4);
            CHECK(b.rowFloors<=9);
            CHECK(b.walk.width>0);
            CHECK(b.footprint.size().x<=b.lot.size().x+.001f);
            CHECK(b.footprint.size().y<=b.lot.size().y+.001f);
            ++built;
            shops+=model.office.shops;
            stone+=b.stone!=gen::StoneHouse::None;
        }
    }
    MESSAGE("Additional buildings ",built,", shops ",shops,", stone ",stone);
    CHECK(built>=10);
    CHECK(shops>0);
    CHECK(stone>0);
}

TEST_CASE("town square furniture keeps the pedestrian circuits and the central aisle clear") {
    town::Plot square;
    square.square=true;
    for (double width:{25.,35.,36.,38.,41.,44.,50.,55.,62.,74.})
        for (double depth:{24.,27.,33.,36.,41.,42.,43.,46.,50.,52.,57.,60.,70.}) {
            square.size={width,depth};
            const auto plan=gen::squareLayout(square);
            CAPTURE(width);
            CAPTURE(depth);
            for (const auto& route:plan.loops) {
                REQUIRE(route.size()>=5);
                CHECK(route.front()==route.back());
                const auto check=[&](glm::dvec2 at,double limit) {
                    double distance=1e6;
                    for(std::size_t k=1;k<route.size();++k)
                        distance=std::min(distance,town::segmentDistance(at,route[k-1],route[k]));
                    CAPTURE(at.x);
                    CAPTURE(at.y);
                    CHECK(distance>limit);
                };
                if(plan.basin) check({0,plan.basin},3.45);
                for(const auto& p:plan.beds) check(p,2.2);
                for(const auto& p:plan.pitches) check(p,3.2);
                for(const auto& p:plan.lamps) check(p,.79);
                for(const auto& b:plan.benches) check(b.at,.95);
            }
            if (width>=44 && depth>=42) {
                CHECK(plan.basin<=-12.);
                CHECK(plan.beds.size()>=4u);
                CHECK(plan.lamps.size()>=4u);
            }
        }
}

TEST_CASE("town square paving follows the plot at every detail, with simple physical furniture" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42).front());
    const auto it=std::find_if(plan.plots().begin(),plan.plots().end(),[](const auto& p){
        return p.square && p.size.x>52. && p.size.y>46.;
    });
    REQUIRE(it!=plan.plots().end());
    const auto cell=grid::cellAt(it->centre.x,it->centre.y);
    const auto origin=grid::cellOrigin(cell);
    std::size_t previous=std::size_t(-1),near=0;
    for(int lod:{0,1,2}) {
        std::vector<Vertex> v;
        gen::addSquares(v,plan,cell,lod);
        if (!lod) near=v.size();
        CHECK(v.size()<previous);
        previous=v.size();
        int pavement=0,lights=0;
        for(const auto& p:v) {
            if(p.material==unsigned(Material::Lamp)) ++lights;
            if((p.windowId>>16)!=0x5351u) continue;
            CHECK(p.material==unsigned(Material::Paving));
            CHECK(p.normal.y>.9f);
            const auto actual=origin+glm::dvec2(p.pos.x,p.pos.z);
            if(glm::distance(actual,it->centre)>glm::length(it->size*.5+1.)+.1) continue;
            if(glm::distance(actual,gen::onPlot(*it,p.uv))<.001) ++pavement;
        }
        CHECK(pavement>=24);
        if(lod<2) CHECK(lights>0);
    }
    std::vector<Vertex> collision;
    gen::addSquares(collision,plan,cell,0,true);
    CHECK(collision.size()<near);
    CHECK(std::none_of(collision.begin(),collision.end(),[](const auto& v){
        return v.material==unsigned(Material::Lamp) || v.material==unsigned(Material::LakeWater);
    }));
}

TEST_CASE("corner gardens use only unclaimed city land, continuous across streaming boundaries" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42).front());
    const auto start=plan.startCentre();
    const auto centre=grid::cellAt(start.x,start.y);
    int sites=0,seams=0;
    for(int dx=-1;dx<=1;++dx) for(int dz=-1;dz<=1;++dz) {
        const grid::CellCoord cell{centre.x+dx,centre.z+dz};
        const gen::CityGround city(plan,cell);
        for(const auto& site:city.gardens()) {
            const auto p=site.at;
            CHECK(city.paved(p)<.1f);
            CHECK_FALSE(plan.nearRail(p,16.));
            CHECK_FALSE(plan.onAirfield(p,14.));
            for(const auto& other:city.gardens())
                if (other.seed!=site.seed) CHECK(glm::distance(p,other.at)>=11.);
            for(const auto& ref:city.roads().roads) {
                const auto& r=*ref.road;
                for(std::size_t k=1;k<r.pts.size();++k)
                    CHECK(town::segmentDistance(p,r.pts[k-1],r.pts[k])>=r.halfCorridor()+4.92);
            }
            const auto owner=grid::cellAt(p.x,p.y);
            if(owner!=cell) {
                const gen::CityGround adjacent(plan,owner);
                CHECK(std::any_of(adjacent.gardens().begin(),adjacent.gardens().end(),
                                  [&](const auto& other){return site.seed==other.seed;}));
                ++seams;
            } else ++sites;
        }
    }
    MESSAGE("Unallocated corners planted ",sites,", crossing a cell boundary ",seams);
    CHECK(sites>=6);
}

TEST_CASE("market merchandise and cafe settings fit inside the awnings and simplify away at distance") {
    for(bool cafe:{true,false}) {
        std::size_t near=0;
        for(int lod:{0,1,2}) {
            std::vector<Vertex> v;
            MeshBuilder m(v);
            if (cafe) gen::outdoorCafe(m,0,0,0,lod);
            else gen::marketStall(m,0,0,0,-1,lod);
            mesh_checks::checkValid(v,.75f);
            for (auto& vertex:v) {
                CHECK(std::abs(vertex.pos.x)<2.13f);
                CHECK(std::abs(vertex.pos.z)<(cafe ? 1.96f : 1.47f));
                CHECK(vertex.pos.y<3.f);
            }
            if (!lod) near=v.size();
            else CHECK(v.size()*2<near);
        }
    }
}

TEST_CASE("urban boulevards only bridge gaps between existing city blocks") {
    std::vector<town::Neighbourhood> hoods(3);
    hoods[1].centre={-335.,0.};
    hoods[2].centre={335.,0.};
    for (auto& h:hoods) { h.zone=grid::Zone::Downtown; h.reach=290.; }
    CHECK(town::boulevardOwner(hoods,{-11.,0.})==1);
    CHECK(town::boulevardOwner(hoods,{11.,0.})==2);
    CHECK(town::boulevardOwner(hoods,{610.,0.})==-1);
    hoods[2].village=true;
    CHECK(town::boulevardOwner(hoods,{0.,0.})==-1);
    CHECK(town::boulevardOwner(hoods,hoods[2].centre)==-1);
    hoods[1].suburb=true;
    CHECK(town::boulevardOwner(hoods,hoods[1].centre)==-1);
}

TEST_CASE("urban boulevards have addresses on both sides without closing the verge" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::planet(42).front());
    const auto& cities=plan.metro().metros();
    REQUIRE(cities.size()>=3);
    int left=0,right=0,inner=0,corners=0;
    std::set<std::uint64_t> seeds;
    for (int i=0;i<3;++i) {
        const auto tile=plan.layout(town::layoutAt(cities[i].centre));
        REQUIRE(tile);
        const auto* park=plan.metroPark(tile->cell);
        for (const auto& plot:tile->plots) {
            if (!plot.rowFloors || plot.verge<3.f) continue;
            REQUIRE(plot.hood>0);
            CHECK(town::hasUrbanFrontage(tile->hoods.at(plot.hood)));
            // A corner apron has a long approach along the angle
            // bisector. Its gate meets two local pavements instead.
            if (plot.cornerShop) {
                ++corners;
                CHECK(tile->hoods.at(plot.hood).polygonSides>=3);
                CHECK(plot.rowFloors>=2);
                CHECK(plot.rowFloors<=6);
                const auto gate=plot.centre+plot.front*(plot.size.y*.5+plot.verge);
                int kerbs=0;
                for (const auto& road:tile->streets.roads) {
                    if (road.hood!=plot.hood || road.sidewalk<1.) continue;
                    for (std::size_t k=1;k<road.pts.size();++k) {
                        const auto at=town::closestOnSegment(gate,road.pts[k-1],road.pts[k]);
                        if (std::abs(glm::distance(gate,at)-road.halfCorridor())<.05)
                            kerbs|=glm::dot(at-gate,plot.right())<0. ? 1 : 2;
                    }
                }
                CHECK(kerbs==3);
                continue;
            }
            CHECK(seeds.insert(plot.seed).second);
            CHECK(plot.rowFloors>=4);
            CHECK(plot.rowFloors<=9);
            CHECK((!park || park->coverage(plot.centre)<=.3f));
            const auto entrance=plot.centre+plot.front*(plot.size.y*.5);
            double best=1.e6;
            bool handed=false;
            for (const auto& road:tile->streets.roads) {
                if (road.hood>=0 || road.sidewalk<1. || road.highwayRoute()) continue;
                for (std::size_t k=1;k<road.pts.size();++k) {
                    const auto a=road.pts[k-1],b=road.pts[k];
                    const double d=town::segmentDistance(entrance,a,b)-road.halfCorridor();
                    if (d>=best) continue;
                    best=d;
                    handed=glm::dot(b-a,plot.right())>0.;
                }
            }
            CHECK(best>=2.79);
            CHECK(best<3.12);
            if (handed) ++left;
            else ++right;
            if (glm::distance(plot.centre,cities[i].centre)<450.) ++inner;
            if (seeds.size()%11==0) {
                CHECK(town::plotClearOfRoads(plot,tile->streets));
                for (int j=0;j<4;++j) {
                    CHECK_FALSE(plan.nearRail(plot.corner(j),10.));
                    CHECK_FALSE(plan.waterReserved(plot.corner(j),14.));
                }
            }
        }
    }
    MESSAGE("New addresses on main streets " << left << " and " << right << ", central " << inner << ", corner gates " << corners);
    CHECK(corners>0);
    CHECK(std::min(left,right)>140);
    CHECK(inner>60);
}
