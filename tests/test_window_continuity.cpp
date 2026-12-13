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
