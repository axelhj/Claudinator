#pragma once

#include "gen/interior.hpp"
#include "gen/parcel_geometry.hpp"
#include "physics.hpp"
#include "parcel_walk.hpp"

#include <doctest.h>

TEST_CASE("parcels: shell, sloping panes and clipped floor agree in Jolt far from the origin") {
    using namespace gen;
    using town::Profile;
    phys::World world;
    for (auto shape:{Profile::Triangle,Profile::Splay,Profile::Skew,Profile::Bevel,
                     Profile::StreetWing,Profile::RearWing}) for (std::uint8_t tilt:{8,10,12,20,22,27}) {
        CAPTURE(tilt);
        CAPTURE(int(shape));
        CellColliders site;
        site.cell={-11742,8842};
        Placement p;
        p.type=BuildingType::Loft;
        p.centre={55.f,120.f};
        p.base=32.f;
        p.footing=31.f;
        p.seed=42;
        p.lot={{-10.f,-9.6f},{10.f,9.6f}};
        p.forward={.6f,.8f};
        p.outline={shape,tilt};
        p.rowFloors=4;
        p.footprint=footprintOf(p.model());
        site.buildings.push_back(p);
        site.boxes=buildingBoxes(p);
        std::vector<std::vector<JPH::BodyID>> byBuilding;
        auto closed=world.addStatic(site,&byBuilding);
        REQUIRE(byBuilding.size()==1);
        CHECK(byBuilding.front()==closed);
        auto plan=interiorPlan(p,grid::cellOrigin(site.cell)).value();
        const auto sides=parcel::walls(p.footprint,p.outline,0);
        const auto inward=[&](const Frame& f) {
            const auto v=-p.forward*f.out.z-glm::vec2(p.forward.y,-p.forward.x)*f.out.x;
            return glm::vec3(v.x,0,v.y);
        };
        // Include all seven walls. Both the facade and stair room are
        // rotated relative to the world grid.
        for (const auto& side:sides) {
            const auto q=plan.world(side.frame.at(.5f*side.width,1.42f,2.f));
            const auto gap=world.sphereCast(q,inward(side.frame),4.f,.13f);
            CHECK(gap==doctest::Approx(1.87f).epsilon(.004f));
        }
        world.remove(closed);
        const auto& wall=sides[sides.count-1];
        const auto& facade=plan.floors.front().facade;
        const float edge=std::min(wall.width*.25f,facade.corner);
        const auto bays=repeatAlong(wall.width-2.f*edge,facade.bay);
        const float x=edge+bays.centre(bays.count/2);
        const auto outside=plan.world(wall.frame.at(x,1.54f,.56f));
        const auto dir=inward(wall.frame);
        auto inside=world.addStatic(interiorShell(plan).collision);
        CHECK(world.sphereCast(outside,dir,1.15f,.08f)<.75f);
        const auto player=plan.world(plan.door+glm::vec3(0,1.12f,1.f));
        CHECK(world.sphereCast(player,inward(sides[0].frame),2.f,.22f)>1.95f);
        const auto landing=plan.world(plan.door+glm::vec3(0,0,-.59f));
        CHECK(world.groundBelow(landing.x,landing.z,p.base+.50f,p.base-.85f)==doctest::Approx(p.base));
        const auto beyond=plan.world(wall.frame.at(x,0,.49f));
        CHECK(world.groundBelow(beyond.x,beyond.z,p.base+.58f,p.base-1.f)<p.base-.95f);
        world.remove(inside);
        REQUIRE(plan.breakWindow(plan.world(wall.frame.at(x,1.54f,-.2f))));
        CHECK(plan.broken.back().face==sides.count-1);
        auto broken=world.addStatic(interiorShell(plan).collision);
        CHECK(world.sphereCast(outside,dir,1.15f,.08f)>1.14f);
        world.remove(broken);
    }
}
