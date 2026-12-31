#pragma once

#include "cars.hpp"
#include "gen/carport.hpp"
#include "gen/parking_pose.hpp"
#include "gen/cell.hpp"
#include "mesh_checks.hpp"
#include "province_survey.hpp"
#include "shared_plan.hpp"

#include <doctest.h>
#include <cstdlib>

namespace ports_test {

struct Counts {
    int police=0,housing=0,commercial=0,basements=0,split=0;
    int total() const { return police+housing+commercial; }
};

inline void exercise(const town::Plan& plan,grid::CellCoord cell,const gen::Placement& b,Counts& counts) {
    CAPTURE(b.seed); CAPTURE(cell.x); CAPTURE(cell.z);
    const gen::carport::Lane lane(b);
    CAPTURE(lane.underground); CAPTURE(lane.police); CAPTURE(lane.length);
    std::vector<Vertex> vertices;
    MeshBuilder m(vertices);
    lane.draw(m,0);
    mesh_checks::checkValid(vertices,.51f);

    phys::World world;
    const auto origin=grid::cellOrigin(cell);
    world.addStatic(gen::cellColliders(plan,cell));
    // The approach or a section of the stall may be over a cell edge.
    const float approach=b.drive.gate.y-b.footprint.max.y+1.f;
    std::vector<grid::CellCoord> loaded{cell};
    for (float end:{-approach-3.f,lane.length}) for (float x:{-2.f,2.f}) {
        const auto v=lane.at(x,0,end);
        const auto other=grid::cellAt(v.x+origin.x,v.z+origin.y);
        if (std::find(loaded.begin(),loaded.end(),other)!=loaded.end()) continue;
        world.addStatic(gen::cellColliders(plan,other));
        loaded.push_back(other);
    }
    counts.split+=loaded.size()>1;
    // The full street cross-section is owned by its centreline cell.
    // A gate near a cell edge may otherwise be suspended above the road
    // cut, without the pavement that carries the approaching wheels.
    const auto at=lane.at(0,0,-approach);
    const auto centre=origin+glm::dvec2(at.x,at.z);
    const auto lo=grid::cellAt(centre.x-16.,centre.y-16.),hi=grid::cellAt(centre.x+16.,centre.y+16.);
    for (int z=lo.z;z<=hi.z;++z) for (int x=lo.x;x<=hi.x;++x) {
        const grid::CellCoord other{x,z};
        if (std::find(loaded.begin(),loaded.end(),other)==loaded.end())
            world.addStatic(gen::cellColliders(plan,other));
    }
    world.step();
    lane.grade([&](float a,float b,float low,float high) {
        REQUIRE(std::abs((high-low)/(b-a))<.23f);
        for (auto across:{-1.17f,0.f,1.17f}) for (auto t:{.125f,.5f,.875f}) {
            const auto v=lane.at(across,glm::mix(low,high,t),glm::mix(a,b,t));
            const auto p=origin+glm::dvec2(v.x,v.z);
            const auto support=world.groundBelow(p.x,p.y,v.y+2.38f,v.y-.12f);
            CAPTURE(a); CAPTURE(across); CAPTURE(t); CAPTURE(v.y); CAPTURE(support);
            CHECK(std::abs(support-v.y)<.01f);
        }
    });
    const auto local=lane.at(0,lane.parkingFloor(),lane.parkingCentre());
    const auto stall=glm::dvec3(origin.x,0,origin.y)+glm::dvec3(local);
    auto gate=stall+glm::dvec3(lane.front.x,0,lane.front.y)*double(lane.parkingCentre()+approach);
    gate.y=world.groundBelow(gate.x,gate.z,lane.base+2.4f,lane.base-5.f);
    CAPTURE(approach); CAPTURE(lane.base); CAPTURE(gate.y);
    REQUIRE(gate.y>lane.base-4.9f);
    for (bool leaving:{true,false}) {
        CAPTURE(leaving);
        const auto dir=glm::dvec2(leaving ? lane.front : -lane.front);
        const auto start=leaving ? stall : gate;
        const auto target=leaving ? gate : stall;
        const auto model=leaving ? gen::Model::Sedan : gen::Model::Hatchback;
        // A vehicle arriving on a steep driveway is already sitting
        // on its tyres. A level spawn there can put its front bumper
        // through the driveway and wedge it against the ground.
        const auto yaw=float(std::atan2(dir.x,dir.y));
        gen::Plant pose{model,{},yaw};
        gen::seatParkedCar(pose,[&](double x,double z) {
            const auto v=glm::dvec2(start.x,start.z)+dir*z+glm::dvec2(dir.y,-dir.x)*x;
            return world.groundBelow(v.x,v.y,start.y+1.5,start.y-1.6);
        });
        const auto rotation=JPH::Quat::sRotation(JPH::Vec3::sAxisY(),yaw) *
                            JPH::Quat::sRotation(JPH::Vec3::sAxisX(),pose.pitch) *
                            JPH::Quat::sRotation(JPH::Vec3::sAxisZ(),pose.roll);
        REQUIRE(std::abs(pose.pos.y-start.y)<.48);
        phys::Vehicle car(world,gen::carSpec(model),{start.x,pose.pos.y+.15,start.z},rotation);
        double progress=0;
        const double route=lane.parkingCentre()+approach;
        for (int tick=0;tick<1500 && progress<route-.06;++tick) {
            car.drive({.throttle=car.forwardSpeed()<4.f ? .63f : 0.f,.brake=car.forwardSpeed()>5.5f},phys::World::kStep);
            world.step();
            car.afterStep();
            const auto d=car.precisePosition()-start;
            progress=glm::dot(dir,glm::dvec2(d.x,d.z));
        }
        const auto finish=car.precisePosition();
        CAPTURE(progress); CAPTURE(route); CAPTURE(finish.y); CAPTURE(target.y);
        CHECK(progress>=route-.06);
        CHECK(std::abs(finish.y-target.y)<.51);
        CHECK(car.body(1.f)[1].y>.85f);
    }
    counts.basements+=lane.underground;
    if (lane.police) ++counts.police;
    else if (b.apartments) ++counts.housing;
    else ++counts.commercial;
}

inline void survey(const town::Plan& plan,int limit) {
    Counts counts;
    for (const auto& s:plan.precincts()) {
        if (!s.headquarters) continue;
        for (const auto& b:gen::planCell(plan,s.cell()))
            if (b.seed==s.seed) exercise(plan,s.cell(),b,counts);
        if (counts.police>=limit) break;
    }
    for (const auto& city:plan.metro().metros()) {
        const auto at=grid::cellAt(city.centre.x,city.centre.y);
        for (int x=-2;x<=2;++x) for (int z=-2;z<=2;++z) {
            const grid::CellCoord cell{at.x+x,at.z+z};
            if (!plan.bounds().contains(cell)) continue;
            for (const auto& b:gen::planCell(plan,cell)) {
                if (b.carport==gen::Carport::None || gen::policeFacility(b.facility)) continue;
                if ((b.apartments ? counts.housing : counts.commercial)<limit) exercise(plan,cell,b,counts);
            }
            if (counts.housing>=limit && counts.commercial>=limit) break;
        }
        if (counts.housing>=limit && counts.commercial>=limit) break;
    }
    MESSAGE(counts.total()<<" return drives through carports at "<<counts.police<<" stations, "
            <<counts.housing<<" apartment blocks and "<<counts.commercial<<" offices, "
            <<counts.basements<<" underground and "<<counts.split<<" across cells");
    CHECK(counts.total()>0);
}

}
