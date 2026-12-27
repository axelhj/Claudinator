#include "gen/facade.hpp"
#include "gen/interior.hpp"
#include "lobby_preview.hpp"
#include "gen/exterior_detail.hpp"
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

TEST_CASE("offices and tower upper floors use commercial glazing while shops keep their display glass") {
    const gen::Footprint lot{{-18,-18},{18,18}};
    for (unsigned seed = 0; seed < 100; ++seed) {
        const auto tower = gen::randomBuilding(gen::BuildingType::HighRise, seed, lot, 0).highRise;
        const auto office = gen::randomBuilding(gen::BuildingType::Office, seed, lot, 0).office;
        for (const auto* facade : {&tower.tower, &tower.podiumFacade, &office.facade}) {
            for (auto cls : {facade->a.glass, facade->b.glass})
                CHECK((cls == gen::Glass::Office || cls == gen::Glass::Curtain));
        }
        CHECK(office.facade.doorSpec.glass == (office.shops ? gen::Glass::Shop : gen::Glass::Office));
    }
}

TEST_CASE("tower street glass selects the matching lobby only at close range") {
    const gen::Footprint lot{{-17,-17},{17,17}};
    const auto model=gen::randomBuilding(gen::BuildingType::HighRise,47,lot,0);
    for(int lod : {0,1,2}) {
        std::vector<Vertex> vertices;
        MeshBuilder m(vertices);
        gen::generateBuilding(m,model,lod);
        int panes=0, proxies=0;
        for (const auto& v : vertices) if (v.windowId == 0x57000000u) {
            CHECK(v.material == unsigned(Material::Glass));
            CHECK(v.pos.y < 8.f);
            ++proxies;
        }
        CHECK((proxies > 0) == (lod == 1));
        for(const auto& v:vertices) if(v.windowId==0x5700002fu) {
            CHECK(v.material==unsigned(Material::CarGlass));
            CHECK(v.pos.y<8.f);
            ++panes;
        }
        CHECK((panes>0)==(lod==0));
    }
}

TEST_CASE("tower lobby lining stays behind the entrance glass including the transom") {
    gen::Placement tower;
    tower.type = gen::BuildingType::HighRise;
    tower.seed = 42;
    tower.lot = {{-18,-18},{18,18}};
    tower.footprint = gen::footprintOf(gen::randomBuilding(tower.type, tower.seed, tower.lot, 0));
    const auto plan = gen::interiorPlan(tower, {0,0});
    REQUIRE(plan);
    const auto& ground = plan->floors.front();
    const float aboveDoor = plan->door.y + plan->aperture.y + .2f;
    const float glass = ground.bounds.max.y - ground.facade.doorSpec.depth + .03f;
    for (int detail : {-1, 0}) {
        const auto room = gen::interiorShell(*plan, detail);
        for (std::size_t i = 0; i + 2 < room.mesh.size(); i += 3) {
            const auto& v = room.mesh[i];
            if (v.normal.z < .99f || v.pos.z < glass - .12f) continue;
            const auto a = room.mesh[i+1].pos, b = room.mesh[i+2].pos;
            const auto lo = glm::min(v.pos, glm::min(a,b)), hi = glm::max(v.pos, glm::max(a,b));
            CHECK_FALSE((lo.x < plan->door.x && hi.x > plan->door.x && lo.y < aboveDoor && hi.y > aboveDoor));
        }
    }
}

TEST_CASE("lobby previews ease through distance, height and abrupt tower changes") {
    CHECK(lobby::range(0.f) == 32.f);
    CHECK(lobby::range(25.f) < lobby::range(5.f));
    for (float speed : {0.f, 12.f, 30.f}) {
        const float reach = lobby::range(speed);
        CHECK(lobby::visibility(3.f, 1.7f, reach) == 1.f);
        CHECK(lobby::visibility(reach, 1.7f, reach) == 0.f);
        CHECK(lobby::visibility(2.f, 9.f, reach) == 0.f);
        CHECK(lobby::visibility(2.f, 7.f, reach) == doctest::Approx(.5f));
        CHECK(lobby::visibility(reach * .65f, 1.7f, reach) == doctest::Approx(.5f));
    }
    for (int fps : {30, 60, 100}) {
        float blend = 0.f;
        for (int i = 0; i < fps; ++i) {
            const float previous = blend;
            blend = lobby::advance(blend, 1.f, 1.f / fps);
            CHECK(blend >= previous);
            CHECK(blend - previous < .07f);
        }
        CHECK(blend == 1.f);
        CHECK(lobby::advance(blend, 0.f, 1.f) > .8f);
        for (int i = 0; i < fps / 2; ++i) blend = lobby::advance(blend, 0.f, 1.f / fps);
        CHECK(blend == 0.f);
    }
}

TEST_CASE("building condition: rare neglect is included in the wear budget for every family") {
    using namespace gen;
    for(int t=0;t<kBuildingTypes;++t) {
        const auto type=BuildingType(t);
        CAPTURE(t);
        int worn=0,severe=0;
        for(unsigned i=0;i<100000;++i) {
            const auto c=buildingCondition(type,i);
            worn+=c!=Condition::Maintained;
            severe+=c==Condition::Neglected;
        }
        MESSAGE(std::string(buildingTypeName(type))," worn including neglected ",worn," of 100000, neglected ",severe);
        CHECK(worn<=20000);
        CHECK(worn>8500);
        CHECK(severe>=850);
        CHECK(severe<5000);
    }
}

TEST_CASE("building condition: walls keep the same wear at street and middle detail") {
    using namespace gen;
    for(const auto type:{BuildingType::HighRise,BuildingType::Villa,BuildingType::Victorian,
                         BuildingType::Warehouse,BuildingType::Barn}) {
        for(const auto condition:{Condition::Maintained,Condition::Worn,Condition::Neglected}) {
            unsigned seed=42;
            while(buildingCondition(type,seed)!=condition) ++seed;
            CAPTURE(seed);
            CAPTURE(buildingTypeName(type));
            const auto building=randomBuilding(type,seed,{{-18,-18},{18,18}},0);
            for (int lod=0;lod<3;++lod) {
                std::vector<Vertex> vertices;
                MeshBuilder m(vertices);
                generateBuilding(m,building,lod);
                int paint=0;
                for (const auto& v:vertices) {
                    if (v.material<unsigned(Material::Concrete) || v.material>unsigned(Material::StandingSeam) ||
                        (v.windowId>>24)!=0x59u) continue;
                    const unsigned intensity=v.windowId&255u;
                    if(!intensity) continue;
                    ++paint;
                    REQUIRE(intensity==(condition==Condition::Worn?145u:246u));
                }
                CHECK((paint>0)==(condition!=Condition::Maintained && lod<2));
            }
        }
    }
}

TEST_CASE("building details: gutters follow the two low eaves or all four edges of a hip") {
    using namespace gen;
    for(int front=0;front<4;++front) for(bool hip:{false,true}) for(bool gable:{false,true}) {
        std::vector<Vertex> v;
        MeshBuilder m(v);
        roofDrainage(m,{{-6,-4},{6,4}},6,.4f,front,hip,gable,9,1);
        bool x=false,z=false;
        for(const auto& a:v) {
            x|=std::abs(a.pos.x)>6.45f;
            z|=std::abs(a.pos.z)>4.45f;
        }
        const bool alongX=(front%2)==int(gable);
        CHECK(x==(hip || !alongX));
        CHECK(z==(hip || alongX));
    }
}
