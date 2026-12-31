#pragma once

#include "province_survey.hpp"
#include "gen/cell.hpp"
#include "gen/parcel_geometry.hpp"
#include <thread>

TEST_CASE("pistol shots from a remote office lobby break the aimed panes from the inside") {
    const auto frame=town::province::startingArea(town::planet(42)[1]);
    const town::Plan plan(frame);
    const auto start=plan.startCentre();
    auto base=grid::cellAt(start.x,start.y);
    int shots=0,visited=0;
    for (int i=0;i<81 && shots<5;++i) {
        const grid::CellCoord cell{base.x+i%9-4,base.z+i/9-4};
        for (const auto& building:gen::planCell(plan,cell)) {
            if (building.type!=gen::BuildingType::Office || building.outline.angular()) continue;
            const auto room=gen::interiorPlan(building,grid::cellOrigin(cell));
            if (!room || room->floors.empty()) continue;
            const auto& p=*room;
            const auto& floor=p.floors.front();
            const auto wall=gen::parcel::walls(floor.bounds,p.outline,floor.base)[0];
            float edge=std::min(floor.facade.corner,wall.width*.25f);
            const auto bays=repeatAlong(wall.width-2.f*edge,floor.facade.bay);
            if (bays.count<4) continue;
            const auto door=p.world(p.door+glm::vec3(0,0,1.3f));
            Play play(plan,nullptr);
            Camera camera;
            play.spawn({door.x,door.z},std::atan2(-p.front.x,p.front.y));
            for (int j=0;j<6000 && !play.settled();++j) {
                play.update({}, {},1.f/60.f,camera);
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            REQUIRE(play.settled());
            if (!play.toggleInterior()) continue;
            for (int j=0;j<47;++j) play.update({.move=-p.front},{},1.f/60.f,camera);
            for (int j=0;j<18;++j) play.update({},{},1.f/60.f,camera);
            if (!play.insideBuilding() || !play.interior() || play.interior()->seed!=p.seed) continue;
            REQUIRE(play.firstPerson());
            REQUIRE(play.inventory().selected()==weapons::Id::Pistol);
            play.setAiming(true);
            ++visited;
            // Inspect from the doorway outwards. A grazing line can hit the
            // inside of one aperture and the outside of its stone neighbour.
            for (int j=1;j<=bays.count && shots<5;++j) {
                const int bay=bays.count/2+(j%2 ? 1 : -1)*((j+1)/2);
                if (bay<0 || bay>=bays.count) continue;
                const auto eye=camera.precisePosition();
                const auto at=p.world(wall.frame.at(edge+bays.centre(bay),1.57f,-.13f));
                const auto outside=eye+(at-eye)*1.12;
                camera.lookAt(at);
                glm::dvec3 hit;
                JPH::BodyID body;
                if (!play.world().sweepRound(eye,outside,{},body,hit)) continue;
                auto test=*play.interior();
                if (!test.breakWindow(hit)) continue;
                const auto rect=test.broken.back().opening;
                const double x=edge+bays.centre(bay);
                const double dx=std::abs(x-glm::dot(p.local(eye)-wall.frame.origin,wall.frame.right));
                const double advance=glm::dot(at-eye,glm::dvec3(p.front.x,0,p.front.y));
                if (advance<.3 || std::min(x-rect.min.x,rect.max.x-x)<.13*dx/advance+.06) continue;
                const auto count=play.interior()->broken.size();
                CAPTURE(door.x);
                CAPTURE(door.z);
                CAPTURE(bay);
                REQUIRE(play.shoot(camera));
                CHECK(play.interior()->broken.size()==count+1);
                CHECK_FALSE(play.world().sweepRound(eye,outside,{},body,hit));
                ++shots;
                for (int j=0;j<20;++j) play.update({},{},1.f/60.f,camera);
            }
            if (shots>=5 || visited>=5) break;
        }
        if (visited>=5) break;
    }
    MESSAGE("Fired at ",shots," panes in ",visited," remote lobbies");
    CHECK(shots>=4);
}
