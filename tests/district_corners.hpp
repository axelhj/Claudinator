#pragma once

#include "district_corner_plots.hpp"
#include "gen/interior.hpp"
#include "gen/front_walk.hpp"
#include "mesh_checks.hpp"

#include <array>

TEST_CASE("districts: forty percent of polygon courts use independent corner positions") {
    using namespace town;
    using namespace town::blocks;
    int total=0;
    for (int n:{3,4,5}) {
        int count=0;
        for (int k=0;k<2000;++k) {
            Neighbourhood hood;
            hood.polygonSides=std::uint8_t(n);
            hood.centre={700.*k,-830.*n};
            hood.centreReach=204.;
            const Polygon ring(hood,42);
            if (!ring.scattered) continue;
            const Polygon again(hood,42);
            double low=1e6,high=0.;
            for (int i=0;i<n;++i) {
                const auto& side=ring.outer[i];
                CHECK(side.corner==again.outer[i].corner);
                CHECK(side.gate==again.outer[i].gate);
                const auto radius=glm::distance(side.corner,hood.centre);
                CHECK(radius<=hood.centreReach+.001);
                low=std::min(low,radius);
                high=std::max(high,radius);
            }
            CHECK(high-low>.001);
            ++count;
        }
        MESSAGE(n," sides, ",count," irregular courts of 2000");
        CHECK(count>680);
        CHECK(count<920);
        total+=count;
    }
    CHECK(total>2260);
    CHECK(total<2540);
}

TEST_CASE("districts: convex three through five sided streets share their corners, courts and mitres") {
    using namespace town;
    using namespace town::blocks;
    double smallest=180.,largest=0.,narrow=1e6,broad=0.;
    for (int n:{3,4,5}) for (int k=0;k<200;++k) {
        Neighbourhood h;
        h.polygonSides=std::uint8_t(n);
        h.centre={1482774.+k*700.,-1578235.+k*16.};
        h.centreReach=164.+k%73;
        h.angle=k*.918384;
        Polygon ring(h,42);
        RoadNet net;
        REQUIRE(ring.eachStreet([&](auto a,auto b,auto c,bool outer) {
            net.roads.push_back({outer ? RoadKind::Collector : RoadKind::Street,
                Polygon::width,Polygon::sidewalk,1,false,{a,b,c}});
            return true;
        }));
        CHECK(net.roads.size()==std::size_t(n*3));
        RoadComponents network(net);
        for (std::size_t i=1;i<net.roads.size();++i) CHECK(network.root(i)==network.root(0));
        for (int i=0;i<n;++i) {
            const Corner cut(ring,i);
            const auto v=cut.along[0],w=cut.along[1];
            CHECK(v.x*w.y-v.y*w.x<0.);
            const double degrees=glm::degrees(std::acos(glm::dot(v,w)));
            smallest=std::min(smallest,degrees);
            largest=std::max(largest,degrees);
            const auto lot=cut.shop(1,{11.4,13.4},4,42);
            narrow=std::min(narrow,double(lot.verge));
            broad=std::max(broad,double(lot.verge));
            const auto gate=lot.centre+lot.front*(lot.size.y*.5+lot.verge);
            for (const auto edge:cut.along) {
                const auto end=cut.apex+edge*120.;
                CHECK(segmentDistance(gate,cut.apex,end)==doctest::Approx(Polygon::corridor).epsilon(.00001));
                for (int j=0;j<4;++j)
                    CHECK(segmentDistance(lot.corner(j),cut.apex,end)>Polygon::corridor+.5);
            }
        }
    }
    MESSAGE("corner angles ",smallest," to ",largest," degrees, forecourt depths ",narrow," to ",broad);
    CHECK(smallest>42.);
    CHECK(largest<128.);
    CHECK(broad>narrow*2.);
}

TEST_CASE("districts: polygon shop entrances, domestic floors and terraces occupy their actual street corners" * doctest::test_suite("full")) {
    using namespace town;
    using namespace town::blocks;
    const auto& plan=planOf(planet(42).front());
    std::array<int,6> sides{},shops{};
    int corners=0,wings=0,entrances=0,courts=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(layoutAt(city.centre));
        REQUIRE(tile);
        for (std::size_t j=1;j<tile->hoods.size();++j) {
            const auto& h=tile->hoods[j];
            if (!h.polygonSides) continue;
            const auto n=h.polygonSides;
            REQUIRE(n>=3);
            REQUIRE(n<=5);
            ++sides[n];
            ++courts;
            const Polygon ring(h,plan.island().seed());
            for (std::size_t i=0;i<tile->plots.size();++i) {
                const auto& lot=tile->plots[i];
                if (lot.hood!=int(j) || !lot.cornerShop) continue;
                CAPTURE(i);
                ++corners;
                CHECK_FALSE(lot.park);
                CHECK(lot.rowFloors>=2);
                const auto curb=lot.centre+lot.front*(lot.size.y*.5+lot.verge);
                double proximity=1e6;
                for (int k=0;k<n;++k) {
                    const Corner cut(ring,k);
                    if (glm::dot(lot.front,-cut.inward)<.999999) continue;
                    proximity=std::min(proximity,glm::distance(cut.apex+cut.inward*(Polygon::corridor/cut.sine),curb));
                }
                CHECK(proximity<.02);
                for (const auto& other:tile->plots)
                    if (other.hood==lot.hood && !other.cornerShop && other.rowFloors &&
                        glm::distance(other.centre,lot.centre)<32.) ++wings;
                const auto cell=grid::cellAt(lot.centre.x,lot.centre.y);
                for (const auto& p:gen::planCell(plan,cell)) {
                    if (p.plot!=-int(i)-2 || !p.cornerShop) continue;
                    ++entrances;
                    ++shops[n];
                    const auto model=p.model();
                    REQUIRE(model.type==gen::BuildingType::Loft);
                    REQUIRE(model.office.shops);
                    CHECK(model.office.facade.floors==lot.rowFloors);
                    CHECK(p.walk.gate.y>p.walk.start.y);
                    CHECK(p.walk.width>=4.f);
                    CHECK(p.walk.mouth>.8f);
                    const auto gate=grid::cellOrigin(cell)+glm::dvec2(p.centre+p.walk.at(1.f)+p.walk.front*p.walk.verge);
                    CHECK(glm::distance(gate,curb)<.32);
                    const auto room=gen::interiorPlan(p,{});
                    REQUIRE(room);
                    CHECK(room->use==gen::InteriorUse::Shop);
                    REQUIRE(room->floors.size()>1);
                    CHECK(room->stairs.has_value());
                    const auto store=gen::interiorLayout(*room,0);
                    const auto home=gen::interiorLayout(*room,1);
                    CHECK(std::any_of(store.rooms.begin(),store.rooms.end(),[](auto& r) {
                        return r.use==gen::RoomUse::Sales;
                    }));
                    CHECK(std::any_of(home.rooms.begin(),home.rooms.end(),[](auto& r) {
                        return r.use==gen::RoomUse::Bedroom;
                    }));
                    CHECK(std::abs(room->door.x)<.12f);
                    CHECK(room->door.z==doctest::Approx(p.footprint.max.y));
                }
            }
        }
        if (courts>21 && shops[3] && shops[4] && shops[5]) break;
    }
    MESSAGE("triangles ",sides[3],", quadrilaterals ",sides[4],", pentagons ",sides[5],", occupied corners ",
            entrances,"/",corners,", adjoining terrace plots ",wings);
    for (int n:{3,4,5}) {
        CHECK(sides[n]>=1);
        CHECK(shops[n]>=1);
    }
    CHECK(courts>=9);
    CHECK(corners>=courts*2);
    CHECK(entrances>=corners*.84);
    CHECK(wings>corners);
}

TEST_CASE("districts: cut-back shop paving follows the taper continuously across terrain cells") {
    terrain::Island land(42);
    land.setPlanet();
    land.setGroundProfile([](std::uint64_t,glm::dvec2) {return 18.;});
    const auto at=[](float x,float z) { return Vertex{{x,18,z},{0,1,0},{},{},0,0}; };
    const std::vector<Vertex> ground{at(0,0),at(0,32),at(32,0),at(32,0),at(0,32),at(32,32)};
    gen::TerrainSurface terrain(ground,1,32.);
    terrain.quadOffsets={0,6};
    gen::FrontWalk walk;
    walk.front={.28f,.96f};
    walk.width=6.f;
    walk.mouth=.91f;
    walk.start={0,0};
    walk.gate={0,14.f};
    walk.verge=.54f;
    const glm::dvec2 centre(31.1,10.);
    const double area=(walk.width+walk.mouth)*walk.gate.y+2.*walk.verge*walk.mouth;
    for (int lod:{0,1}) {
        int sides=0,seams=0;
        double projected=0.;
        for (const double x:{0.,32.}) {
            const glm::dvec2 origin(x,0);
            std::vector<Vertex> mesh;
            gen::drawWalk(mesh,terrain,centre-origin,walk,7,lod,land,origin,0.f,Material::Concrete,0.,true);
            mesh_checks::checkValid(mesh);
            for (const auto& v:mesh) {
                const auto p=origin+glm::dvec2(v.pos.x,v.pos.z);
                const auto d=glm::vec2(p-centre);
                const float across=glm::dot(d,walk.right()),along=glm::dot(d,walk.front);
                if (v.material==unsigned(Material::Kerb)) {
                    CHECK(v.windowId==0);
                    CHECK(std::abs(across)>.86f);
                    ++sides;
                } else {
                    CHECK(v.material==unsigned(Material::Paving));
                    CHECK(v.windowId==0x53510002u);
                    CHECK(std::abs(v.uv.x-1.95f*across)<.0002f);
                    CHECK(std::abs(v.uv.y-(1.95f*along-5.62f))<.0002f);
                    seams+=int(std::abs(p.x-32.)<.0001);
                }
            }
            mesh_checks::forEachTriangle(mesh,[&](const auto& a,const auto& b,const auto& c) {
                projected+=mesh_checks::triCross(a,b,c).y*.5;
            });
        }
        CHECK(sides>12);
        CHECK(seams>2);
        CHECK(std::abs(projected-area)<.002);
    }
}
