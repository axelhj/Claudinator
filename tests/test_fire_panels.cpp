#include "fire.hpp"
#include "gen/interior.hpp"

#include <doctest.h>

namespace {
gen::Placement tower35() {
    gen::Placement p;
    p.type=gen::BuildingType::HighRise;
    p.lot={{-16,-15},{16,15}};
    p.centre={112,120};
    p.forward={.6f,.8f};
    p.base=30;
    p.footing=29;
    p.seed=43;
    p.footprint=gen::footprintOf(p.model());
    return p;
}

double coverage(const fire::Structure& s,const gen::InteriorFloor& f) {
    double length=0.,gap=0.;
    for (const auto& [wall,width]:footprintWalls(f.bounds.min,f.bounds.max,(f.base+f.top)*.5f)) {
        length+=width;
        for (int i=0;i<200;++i) {
            const auto at=wall.at(width*((i+.5f)/200.f),0);
            if (std::any_of(s.breaches.begin(),s.breaches.end(),[&](const auto& b){return b.covers(at);}))
                gap+=width/200.;
        }
    }
    return gap/length;
}
}

TEST_CASE("storey 25 of 35 loses wall sections independently before sustained heat removes half the perimeter") {
    const auto p=tower35();
    const grid::CellCoord cell{-37,49};
    auto plan=*gen::interiorPlan(p,grid::cellOrigin(cell));
    REQUIRE(plan.floors.size()==35);
    const auto& f=plan.floors[24];
    const auto at=plan.world({f.bounds.centre().x,f.base+1.6f,f.bounds.max.y});
    for (auto payload:{fire::Payload::Missile,fire::Payload::Napalm}) {
        fire::Scene scene;
        fx::Particles fx;
        std::vector<fx::Source> out;
        const auto strike=[&] { scene.impact(p,cell,{at.x,at.z},5.5f,true,5.5f,at.y,payload); };
        strike();
        REQUIRE(scene.state(cell,p.seed));
        const auto& s=*scene.state(cell,p.seed);
        REQUIRE(s.breaches.size()==1);
        CHECK(s.breaches.front().covers(plan.local(at)));
        CHECK(coverage(s,f)<.10);
        CHECK(s.extra.empty());
        scene.update(.72,at,fx,out);
        strike();
        REQUIRE(s.breaches.size()==2);
        CHECK(s.breaches[0].hit!=s.breaches[1].hit);
        CHECK(coverage(s,f)<.18);
        for (int i:{23,25}) {
            CHECK(std::any_of(s.extra.begin(),s.extra.end(),[&](const auto& area) {
                return area.bottom==plan.floors[i].base && area.stage==fire::Stage::Vented;
            }));
            CHECK(coverage(s,plan.floors[i])==0.);
        }
        scene.update(130.,at,fx,out);
        CHECK_FALSE(s.ruined());
        CHECK_FALSE(s.burning());
        for (int level=0;level<35;++level) {
            const double fraction=coverage(s,plan.floors[level]);
            CAPTURE(level); CAPTURE(fraction);
            if (level>=23 && level<=25) {
                MESSAGE("storey ",level+1," lost ",100.*fraction,"% of walls");
                CHECK(fraction>=.43);
                CHECK(fraction<=.56);
            } else CHECK(fraction==0.);
        }
        const auto count=s.breaches.size();
        scene.update(100.,at,fx,out);
        CHECK(s.breaches.size()==count);
    }
}

TEST_CASE("napalm burns outside a house before the room lights and does not demolish it") {
    gen::Placement p;
    p.type=gen::BuildingType::Victorian;
    p.seed=42;
    p.lot={{-10,-9},{10,9}};
    p.footprint=gen::footprintOf(p.model());
    const auto plan=*gen::interiorPlan(p,{});
    const auto& face=plan.floors.front().bounds;
    const auto at=plan.world({face.centre().x,1.6f,face.max.y});
    fire::Scene scene;
    fx::Particles fx;
    std::vector<fx::Source> out;
    scene.impact(p,{},{at.x,at.z},6.f,true,6.f,at.y,fire::Payload::Napalm);
    REQUIRE(scene.state({},p.seed));
    const auto& s=*scene.state({},p.seed);
    const auto room=plan.local(at)-glm::vec3(0,0,1.3f);
    scene.update(3.9,at,fx,out);
    CHECK_FALSE(s.affected(room));
    REQUIRE_FALSE(out.empty());
    for (const auto& source:out) CHECK(plan.local(source.at).z>=face.max.y-.15f);
    scene.update(.2,at,fx,out);
    CHECK(s.affected(room));
    CHECK_FALSE(s.ruined());
    CHECK(s.breaches.empty());
}

TEST_CASE("a single missile on a tower setback never burns through to adjacent storeys") {
    gen::Placement p=tower35();
    p.lot={{-25,-24},{25,24}};
    for (p.seed=1;p.seed<300;++p.seed) {
        p.footprint=gen::footprintOf(p.model());
        if (gen::buildingBoxes(p).size()>1) break;
    }
    const auto plan=*gen::interiorPlan(p,{});
    const auto& floors=plan.floors;
    std::size_t index=1;
    while (index<floors.size() && floors[index].bounds.max==floors.front().bounds.max) ++index;
    REQUIRE(index+1<floors.size());
    const auto& first=floors[index];
    const auto& f=floors[index+1];
    // This window is also within the blast radius of the lower, wider podium.
    const auto local=glm::vec3(f.bounds.centre().x,f.base+.85f,f.bounds.max.y);
    REQUIRE(local.y-first.base<5.5f);
    const auto hit=plan.world(local);
    fire::Scene scene;
    scene.impact(p,{},{hit.x,hit.z},5.5f,true,5.5f,hit.y,fire::Payload::Missile);
    const auto* s=scene.state({},p.seed);
    REQUIRE(s);
    REQUIRE(s->breaches.size()==1);
    CHECK(s->breaches.front().covers(local));
    fx::Particles fx;
    std::vector<fx::Source> out;
    scene.update(130.,hit,fx,out);
    CHECK(s->extra.empty());
    CHECK(coverage(*s,f)>.40);
    for (const auto& cut:s->breaches) {
        CHECK(cut.bottom==f.base);
        CHECK(cut.top==f.top);
    }
}
