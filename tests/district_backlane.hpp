#pragma once

#include "gen/backlane_paving.hpp"
#include "gen/cell.hpp"
#include "gen/interior.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace backlane_checks {

inline gen::Placement box(float x,std::uint64_t seed) {
    gen::Placement p;
    p.centre={x,118};
    p.seed=seed;
    p.footprint={{-6,-8},{6,8}};
    p.lot={{-7,-9},{7,9}};
    return p;
}

inline std::vector<std::uint8_t> masks(gen::Placement a,gen::Placement b) {
    const std::array pair{a,b};
    return gen::backlane::screens({0,0},pair,[](auto){ return std::span<const gen::Placement>{}; });
}

}

TEST_CASE("districts: incidental lanes screen long facing walls but leave entrances and open corners intact") {
    using namespace backlane_checks;
    auto a=box(64,123),b=box(78,456);
    const auto paths=gen::backlane::paths(std::array{a,b});
    REQUIRE(paths.size()==1);
    CHECK(paths[0].covers({71.,118.},0.));
    CHECK_FALSE(paths[0].covers({69.8,118.},0.));
    CHECK(paths[0].covers({69.8,118.},1.08));
    CHECK_FALSE(paths[0].covers({71.,107.},1.08));
    const auto both=masks(a,b);
    REQUIRE(both.size()==2);
    CHECK(both[0]==2);
    CHECK(both[1]==8);
    b.forward=glm::normalize(glm::vec2{.064f,1.f});
    CHECK(masks(a,b)==both);
    b.forward={0,1};
    b.centre.y+=10;
    CHECK(masks(a,b).empty());
    b.centre.y-=10;
    b.centre.x+=2.5;
    CHECK(masks(a,b).empty());
    b.centre.x-=2.5;
    a.partyWalls=2;
    CHECK(masks(a,b).empty());
    a.partyWalls=0;
    b.mewsStep=-1;
    CHECK(masks(a,b).empty());
    b.mewsStep=0;
    a.carport=gen::Carport::Underground;
    CHECK(masks(a,b).empty());
    a.carport=gen::Carport::None;
    a.forward={1,0};
    b.forward={-1,0};
    b.centre.x+=4;
    CHECK(masks(a,b).empty());
}

TEST_CASE("districts: adjacent cells agree on the pavement, drains and walls of a narrow passage") {
    using namespace gen;
    constexpr float size=float(grid::kCellSize);
    const auto a=backlane_checks::box(size-7,33),b=backlane_checks::box(7,122);
    const auto at=[&](grid::CellCoord cell) {
        if (cell.z==0 && cell.x==0) return std::vector{a};
        if (cell.z==0 && cell.x==1) return std::vector{b};
        return std::vector<Placement>{};
    };
    const auto point=[](float x,float z) {
        Vertex v{};
        v.pos={x,.02f*z,z};
        v.normal=glm::normalize(glm::vec3{0,1,-.02f});
        return v;
    };
    const std::vector mesh{point(0,0),point(0,size),point(size,0),
                           point(size,0),point(0,size),point(size,size)};
    TerrainSurface ground(mesh,1,size);
    ground.quadOffsets={0,mesh.size()};
    for (int x:{0,1}) {
        const grid::CellCoord cell{x,0};
        const auto mask=backlane::screens(cell,at(cell),at);
        REQUIRE(mask.size()==1);
        CHECK(mask[0]==(x ? 8 : 2));
        for (int lod:{0,1}) {
            std::vector<Vertex> pavement;
            std::vector sites{backlane::Site(a),backlane::Site(b,{size,0})};
            if (x==1) std::reverse(sites.begin(),sites.end());
            backlane::paving(pavement,ground,grid::cellOrigin(cell),sites,lod);
            REQUIRE(!pavement.empty());
            REQUIRE(pavement.size()%3==0);
            bool drain=false;
            double area=0;
            for (std::size_t i=0;i<pavement.size();i+=3) {
                const auto p=pavement[i].pos;
                drain|=pavement[i].material==unsigned(Material::Aluminum);
                CHECK(p.x>=0);
                CHECK(p.x<=size);
                CHECK(std::abs(p.y-.02f*p.z-(lod ? .071f : .029f))<.001f);
                area+=.5*glm::cross(pavement[i+1].pos-p,pavement[i+2].pos-p).y;
            }
            CHECK(drain==(lod==0));
            CHECK(std::abs(area-16.)<.003);
        }
    }
}

TEST_CASE("districts: service wall stays opaque even on glass buildings") {
    auto site=backlane_checks::box(83,117);
    site.alleyWalls=2;
    const auto walls=footprintWalls(site.footprint.min,site.footprint.max,0);
    auto spec=site.model().office.facade;
    REQUIRE(spec.alleyWalls==2);
    spec.wall.material=spec.groundWall.material=Material::Glass;
    const auto clear=[&](int face,int lod) {
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::buildFacade(m,walls[face],spec,face,lod);
        CHECK(!vertices.empty());
        return std::none_of(vertices.begin(),vertices.end(),[](const auto& v) {
            return v.windowId || v.material==unsigned(Material::Glass) || v.material==unsigned(Material::CarGlass);
        });
    };
    for (int lod:{0,1,2}) CHECK(clear(1,lod));
    CHECK_FALSE(clear(0,0));
    CHECK_FALSE(clear(3,0));
    auto room=gen::interiorPlan(site,{10000.,40000.});
    REQUIRE(room);
    const auto& floor=room->floors.back();
    const auto pane=[&](int side) {
        const auto w=footprintWalls(floor.bounds.min,floor.bounds.max,floor.base)[side];
        const float edge=std::min(w.width*.25f,floor.facade.corner);
        const auto bays=repeatAlong(w.width-2.f*edge,floor.facade.bay);
        return room->world(w.frame.at(edge+bays.centre(0),1.4f,-.1f));
    };
    CHECK_FALSE(room->breakWindow(pane(1)));
    CHECK(room->breakWindow(pane(3)));
}

TEST_CASE("districts: genuine narrow lanes have repeatable wall masks across streamed cells") {
    const auto& plan=plan42();
    constexpr int n=town::kCellsPerLayoutSide;
    int total=0,sides=0;
    for (const auto& city:plan.metro().metros()) {
        const auto tile=plan.layout(town::layoutAt(city.centre));
        if (!tile) continue;
        for (int x=0;x<n;++x) for (int z=0;z<n;++z) {
            const grid::CellCoord cell{tile->cell.x*n+x,tile->cell.y*n+z};
            const auto lots=gen::planCell(plan,cell);
            if (lots.empty()) continue;
            const auto other=gen::planCell(plan,cell);
            REQUIRE(other.size()==lots.size());
            for (std::size_t i=0;i<lots.size();++i) {
                const auto& p=lots[i];
                CHECK(p.alleyWalls==other[i].alleyWalls);
                if (!p.alleyWalls) continue;
                CHECK(gen::backlane::urban(p));
                CHECK((p.alleyWalls&(p.partyWalls|1u))==0);
                if (p.carport!=gen::Carport::None) CHECK((p.alleyWalls&2u)==0);
                ++total;
                if (p.alleyWalls&(2u|8u)) ++sides;
            }
        }
        if (total>40) break;
    }
    CHECK(total>0);
    CHECK(sides>0);
}
