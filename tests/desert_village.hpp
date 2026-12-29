#pragma once

#include "gen/cell.hpp"
#include "gen/interior.hpp"
#include "gen/ruins.hpp"
#include "mesh_checks.hpp"
#include "shared_plan.hpp"

TEST_CASE("desert houses retain the central door, whitewash and one to three accessible storeys") {
    int stores[4]{};
    int fort=0,brick=0;
    for (int i=0;i<96;++i) {
        CAPTURE(i);
        gen::Placement lot;
        lot.type=gen::BuildingType::Villa;
        lot.desert=true;
        lot.seed=rng::hash(42,i);
        lot.footing=-.6f;
        const float width=i%4==0 ? 34.f : i%2 ? 10.f : 21.f;
        const auto half=glm::vec2(.5f*width,i%4==0 ? 14.f : 10.f);
        lot.lot={-half,half};
        const auto b=lot.model();
        const auto& home=b.villa;
        const auto& facade=home.facade;
        lot.footprint=gen::footprintOf(b);
        REQUIRE(home.desert);
        REQUIRE(facade.floors>=1);
        REQUIRE(facade.floors<=3);
        ++stores[facade.floors];
        if (facade.wall.material==Material::Brick) ++brick;
        else CHECK(glm::all(glm::greaterThan(facade.wall.tint,glm::vec3(.70f))));
        CHECK(glm::all(glm::greaterThan(lot.footprint.min,lot.lot.min)));
        CHECK(glm::all(glm::lessThan(lot.footprint.max,lot.lot.max)));
        const auto floor=gen::interiorPlan(lot,{});
        REQUIRE(floor);
        CHECK(floor->use==gen::InteriorUse::House);
        CHECK(int(floor->floors.size())==facade.floors);
        CHECK(std::abs(floor->door.x)<.001f);
        CHECK(lot.footprint.max.y-floor->door.z<5.5f);
        CHECK(floor->aperture.x>.55f);
        if (facade.floors>1) REQUIRE(floor->stairs);
        if (home.fortified()) {
            ++fort;
            const auto boxes=gen::buildingBoxes(lot);
            REQUIRE(boxes.size()>8);
            int towers=0;
            for (std::size_t k=1;k<boxes.size();++k) {
                const auto& box=boxes[k];
                if (box.half.y>4.f && box.centre.z>home.box.max.y) ++towers;
                if (box.centre.z+box.half.z<=floor->door.z || box.centre.y-box.half.y>2.24f) continue;
                CHECK(std::abs(box.centre.x-floor->door.x)-box.half.x>1.3f);
            }
            CHECK(towers==2);
            fire::Structure damage;
            damage.stage=fire::Stage::Collapsed;
            gen::CellColliders burnt;
            gen::ruinBoxes(burnt,lot,damage);
            CHECK(std::count_if(burnt.boxes.begin(),burnt.boxes.end(),[&](const auto& box){
                return box.half.y>4.f && box.centre.z>home.box.max.y;
            })==2);
        }
        if (i>=16) continue;
        mesh_checks::checkValid(gen::interiorShell(*floor).mesh);
        for (int lod=0;lod<3;++lod) {
            CAPTURE(lod);
            std::vector<Vertex> vertices;
            MeshBuilder m(vertices);
            gen::generateBuilding(m,b,lod);
            mesh_checks::checkValid(vertices);
            float extent=0;
            for (const auto& v:vertices) {
                const auto d=glm::abs(glm::vec2(v.pos.x,v.pos.z))-half;
                extent=std::max({extent,d.x,d.y});
            }
            CHECK(extent<.01f);
        }
    }
    CHECK(stores[1]>0);
    CHECK(stores[2]>0);
    CHECK(stores[3]>0);
    CHECK(brick>0);
    CHECK(brick<18);
    CHECK(fort>=24);
}

TEST_CASE("desert villages put walled compounds and low homes along rural streets" * doctest::test_suite("full")) {
    const auto& plan=planOf(town::catalogue(42)[town::kDesertRegion]);
    int villages=0,houses=0,forts=0;
    for (const auto& hood:plan.hoods()) {
        if (!hood.village) continue;
        const auto cell=grid::cellAt(hood.centre.x,hood.centre.y);
        for (const auto& lot:gen::planCell(plan,cell)) {
            if (!lot.desert) continue;
            ++houses;
            forts+=lot.model().villa.fortified();
            CHECK(lot.walk.width>0);
        }
        if (++villages>=24) break;
    }
    MESSAGE(villages," village centres, ",houses," desert houses, ",forts," with courtyard towers");
    CHECK(houses>10);
    CHECK(forts>0);
}
