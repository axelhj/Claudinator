#include "gen/facade.hpp"
#include "gen/cell.hpp"
#include "gen/distant_building.hpp"
#include <doctest.h>
#include <set>
TEST_CASE("near and middle facade windows retain identical room identities") {
    gen::FacadeSpec facade; facade.seed = 42; facade.floors = 8;
    facade.a = facade.b = gen::defaultWindow(gen::WindowKind::Punched);
    const auto walls = footprintWalls({-10,-8}, {10,8}, 0);
    std::set<std::uint32_t> ids[2];
    for (int lod = 0; lod < 2; ++lod) {
        std::vector<Vertex> vertices; MeshBuilder mesh(vertices);
        gen::buildFacade(mesh, walls[0], facade, 0, lod);
        for (const auto& v : vertices) if (v.material == std::uint32_t(Material::Glass)) ids[lod].insert(v.windowId);
    }
    CHECK_FALSE(ids[0].empty());
    CHECK(ids[0] == ids[1]);
}
TEST_CASE("distant residential and office walls retain emissive-window metadata") {
    for (auto type : {gen::BuildingType::Victorian, gen::BuildingType::Villa, gen::BuildingType::Office, gen::BuildingType::Loft}) {
        gen::Placement building; building.type = type; building.seed = 42; building.lot = {{-10,-10},{10,10}};
        building.footprint = gen::footprintOf(gen::randomBuilding(type,42,building.lot,0));
        std::vector<Vertex> vertices; MeshBuilder mesh(vertices);
        gen::addDistantBuilding(mesh, building);
        int walls = 0;
        for (const auto& v : vertices) walls += (v.windowId >> 31) != 0 && std::abs(v.normal.y) < .3f;
        CHECK(walls >= 12);
    }
}

TEST_CASE("painted upper rows advance the same light circuit as each detailed elevation") {
    for (auto kind : {gen::WindowKind::Punched, gen::WindowKind::Ribbon, gen::WindowKind::CurtainWall}) {
        gen::FacadeSpec f;
        f.seed = 78903;
        f.floors = 43;
        f.groundHeight = 5.f;
        f.floorHeight = 3.76f;
        f.a = f.b = gen::defaultWindow(kind);
        const auto walls = footprintWalls({-14,-12}, {14,12}, 0);
        std::set<unsigned> floors;
        for (int face = 0; face < 4; ++face) {
            std::vector<Vertex> painted;
            MeshBuilder far(painted);
            gen::buildFacade(far,walls[face],f,face,2);
            unsigned salt = 256;
            for (const auto& v : painted) {
                if (!(v.windowId >> 31) || v.pos.y > .001f) continue;
                salt = v.windowId & 255;
            }
            REQUIRE(salt < 256);
            for (const auto& v : painted) if (v.windowId >> 31) {
                const bool upper = v.pos.y > f.groundHeight || (v.pos.y == f.groundHeight && v.uv.y == 0.f);
                CHECK((v.windowId & 255) == ((salt + (upper ? 73 : 0)) & 255));
                if (upper && v.uv.y > 0) CHECK(v.uv.y == f.floors - 1);
            }
            for (int lod : {0,1}) {
                std::vector<Vertex> near;
                MeshBuilder detail(near);
                gen::buildFacade(detail,walls[face],f,face,lod);
                std::set<unsigned> circuits;
                for (std::size_t i=0; i<near.size(); i+=3) {
                    const auto id=near[i].windowId;
                    if (!id || near[i].material != std::uint32_t(Material::Glass)) continue;
                    const float y=(near[i].pos.y+near[i+1].pos.y+near[i+2].pos.y)/3.f;
                    const unsigned floor=y<f.groundHeight ? 0u : 1u+unsigned((y-f.groundHeight)/f.floorHeight);
                    CHECK(((id >> 20) & 255u) == ((salt + 73u*floor) & 255u));
                    circuits.insert((id >> 20) & 255u);
                }
                CHECK(circuits.size() == std::size_t(f.floors));
                if (floors.empty()) floors=circuits;
                CHECK(floors == circuits);
            }
        }
    }
}

TEST_CASE("distant tower keeps the exact painted facade and crown across the tile handoff") {
    for (unsigned seed : {17u, 42u, 142u, 250u}) {
        gen::Placement p;
        p.type=gen::BuildingType::HighRise;
        p.seed=seed;
        p.lot={{-22,-18},{22,18}};
        const auto model=gen::randomBuilding(p.type,seed,p.lot,0);
        p.footprint=gen::footprintOf(model);
        std::vector<Vertex> a,b;
        MeshBuilder local(a), distant(b);
        gen::generateBuilding(local,model,2);
        gen::addDistantBuilding(distant,p);
        REQUIRE(a.size()==b.size());
        for (std::size_t i=0; i<a.size(); ++i) {
            CHECK(a[i].windowId==b[i].windowId);
            CHECK(a[i].pos==b[i].pos);
            CHECK(a[i].color==b[i].color);
            CHECK(a[i].uv==b[i].uv);
        }
    }
}

TEST_CASE("tower street glass selects the matching lobby only at close range") {
    const gen::Footprint lot{{-17,-17},{17,17}};
    const auto model=gen::randomBuilding(gen::BuildingType::HighRise,47,lot,0);
    for(int lod : {0,1,2}) {
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::generateBuilding(m,model,lod);
        int panes=0;
        for(const auto& v:vertices) if(v.windowId==0x5700002fu) {
            CHECK(v.material==unsigned(Material::CarGlass));
            CHECK(v.pos.y<8.f);
            ++panes;
        }
        CHECK((panes>0)==(lod==0));
    }
}
