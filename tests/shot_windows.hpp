#pragma once
#include "interior_draw.hpp"
#include "play.hpp"

#include <doctest.h>

inline bool entranceSolid(Play& play,const gen::InteriorPlan& p) {
    JPH::BodyID body;
    glm::vec3 hit;
    const glm::vec3 from(p.world(p.door + glm::vec3(0,1.15f,1.f)));
    return play.world().castRay(from,{-p.front.x,0,-p.front.y},2.f,body,hit);
}

inline void checkClosedEntrance(Play& play,const gen::InteriorPlan& p) {
    CHECK_FALSE(play.insideBuilding());
    CHECK(play.interior()==nullptr);
    CHECK(entranceSolid(play,p));
}

inline void checkShotWindow(Play& play,Camera& camera,const gen::InteriorPlan& p,const auto& settle) {
    const auto entrance=p.world(p.door + glm::vec3(0,0,1.35f));
    const auto checkExterior=[&] {
        checkClosedEntrance(play,p);
        float visibility=0.f;
        const auto* room=play.lobby(camera.precisePosition(),1.f/60.f,visibility);
        REQUIRE(room);
        CHECK(visibility==1.f);
        CHECK(room->origin==p.origin);
        REQUIRE(room->broken.size()==1);
        vk::DrawUniforms u{};
        interiorOpenings(u,*room,p.origin,{},-1,visibility);
        REQUIRE(u.uOpeningCount==1);
        const auto cut=u.uOpenings[0].value, plane=u.uOpenings[1].value;
        const auto through=glm::vec3(-plane.x,0,-plane.y);
        const auto centre=glm::vec3(p.origin)+glm::vec3(cut)+glm::vec3(0,.5f*plane.z,0);
        JPH::BodyID body;
        glm::vec3 hit;
        CHECK_FALSE(play.world().castRay(centre-through*.45f,through,.8f,body,hit));
    };
    checkExterior();
    // Force the entire previous collider ring out of memory.
    play.spawn({entrance.x+5.0*grid::kCellSize,entrance.z},0.f);
    play.update({}, {},1.f/60.f,camera);
    CHECK_FALSE(entranceSolid(play,p));
    play.spawn({entrance.x,entrance.z},std::atan2(-p.front.x,p.front.y));
    REQUIRE(settle(play,camera,3000,8));
    checkExterior();
    REQUIRE(play.toggleInterior());
    REQUIRE(play.interior());
    REQUIRE(play.interior()->broken.size()==1);
}

inline void checkExposedFloors() {
    using T=gen::BuildingType;
    for (auto type:{T::Office,T::HighRise,T::Villa}) {
        CAPTURE(int(type));
        gen::Placement b;
        b.type=type;
        b.seed=42;
        b.forward={.6f,.8f};
        b.centre={24.f,36.f};
        b.base=55.f;
        b.lot={{-18,-18},{18,18}};
        auto p=gen::interiorPlan(b,{20224,-28928});
        REQUIRE(p);
        const int last=int(p->floors.size())-1;
        REQUIRE(last>=0);
        for (int face:{2,3}) {
            const auto& f=p->floors[face==2 ? last : 0];
            const auto wall=footprintWalls(f.bounds.min,f.bounds.max,f.base)[face];
            const float edge=std::min(f.facade.corner,wall.width*.25f);
            const auto bays=repeatAlong(wall.width-2.f*edge,f.facade.bay);
            REQUIRE(p->breakWindow(p->world(wall.frame.at(edge+bays.centre(0),1.4f,-.1f))));
        }
        vk::DrawUniforms outdoor{},indoor{};
        interiorOpenings(outdoor,*p,p->origin,{},-1,1.f);
        interiorOpenings(indoor,*p,p->origin,{},last,1.f);
        REQUIRE(outdoor.uOpeningCount==2);
        REQUIRE(indoor.uOpeningCount>outdoor.uOpeningCount);
        const int offset=2*(indoor.uOpeningCount-outdoor.uOpeningCount);
        for (int i=0;i<4;++i)
            CHECK(outdoor.uOpenings[i].value==indoor.uOpenings[offset+i].value);
        const auto preview=gen::interiorShell(*p,-1);
        const auto layout=gen::interiorLayout(*p,last);
        const float y=last ? p->floors.back().base : p->door.y;
        const auto& mesh=preview.mesh;
        CHECK(std::any_of(mesh.begin(),mesh.end(),[&](const auto& v) {
            return v.normal.y>.99f && std::abs(v.pos.y-y)<.02f;
        }));
        // A furniture corner must match the layout for the shot floor.
        CHECK(std::any_of(layout.parts.begin(),layout.parts.end(),[&](const auto& part) {
            return part.lo.y>y+.05f && std::any_of(mesh.begin(),mesh.end(),[&](const auto& v) {
                return glm::distance(v.pos,part.hi)<.001f;
            });
        }));
    }
}
