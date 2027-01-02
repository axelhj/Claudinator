#pragma once

#include "gen/blast_facade.hpp"
#include "gen/roof_damage.hpp"
#include "mesh_checks.hpp"
#include "province_survey.hpp"
#include "save_game.hpp"

namespace {

// Vertical hit against actual triangles, including shallow roof skin,
// vents, the backing sheet and the temporary ceiling above a burnt room.
float surfaceAt(const std::vector<Vertex>& mesh,glm::vec2 at) {
    float highest=-1.e6f;
    mesh_checks::forEachTriangle(mesh,[&](const Vertex& a,const Vertex& b,const Vertex& c) {
        const auto v=b.pos-a.pos,w=c.pos-a.pos;
        const float det=v.x*w.z-w.x*v.z;
        if (std::abs(det)<1.e-7f) return;
        const auto q=at-glm::vec2(a.pos.x,a.pos.z);
        const auto x=(q.x*w.z-q.y*w.x)/det,z=(q.y*v.x-q.x*v.z)/det;
        if (x>=-.00001f && z>=-.00001f && x+z<=1.00001f)
            highest=std::max(highest,a.pos.y+x*v.y+z*w.y);
    });
    return highest;
}

TEST_CASE("roof strike: a bomb opens the hit panel through exterior, interior and saved collision") {
    const grid::CellCoord cell{-15079,15754};
    for (auto type:{gen::BuildingType::Office,gen::BuildingType::HighRise,
                    gen::BuildingType::Warehouse,gen::BuildingType::Flex}) {
        CAPTURE(int(type));
        auto p=target(type);
        p.centre={102,116};
        auto plan=gen::interiorPlan(p,grid::cellOrigin(cell));
        REQUIRE(plan);
        const auto& floor=plan->floors.back();
        const auto bounds=plan->hall ? plan->hall->bounds : floor.bounds;
        const auto at=bounds.centre()+glm::vec2(1.13f,-.41f);
        const float top=plan->hall ? plan->hall->height : floor.top;
        const auto hit=plan->world({at.x,top,at.y});
        fire::Scene fires;
        fires.impact(p,cell,{hit.x,hit.z},blast::FighterBomb::radius,true,blast::FighterBomb::core,hit.y);
        REQUIRE(fires.changes(cell));
        saves::Cell record,restored;
        record.damage=*fires.changes(cell);
        REQUIRE(saves::decode(saves::encode(record),restored));
        const auto* damage=restored.damage.find(p.seed);
        REQUIRE(damage);
        CHECK_FALSE(damage->ruined());
        REQUIRE(damage->breaches.size()==1);
        const auto& cut=damage->breaches.front();
        REQUIRE(cut.roof);
        CHECK(std::abs(cut.top-top)<.001f);
        CHECK(glm::distance(glm::vec2(cut.hit.x,cut.hit.z),at)<.001f);
        CHECK_FALSE(cut.airborne);
        fx::Particles fragments;
        std::vector<fx::Source> heat;
        fires.update(.05,hit,fragments,heat);
        CHECK(std::any_of(fragments.all().begin(),fragments.all().end(),[&](const auto& particle) {
            return particle.kind==fx::Kind::Slab && glm::distance(particle.pos,hit)<cut.radius;
        }));
        for (int lod=0;lod<3;++lod) {
            CAPTURE(lod);
            std::vector<Vertex> mesh;
            MeshBuilder m(mesh);
            gen::generateBuilding(m,p.model(),lod);
            CHECK(surfaceAt(mesh,at)>top-.35f);
            gen::blastFacade(m,0,p,*damage,lod);
            const auto open=surfaceAt(mesh,at);
            CHECK(open<top-1.f);
            CHECK(open>=cut.bottom-.2f);
            const auto side=glm::vec2(bounds.min.x+1.1f,at.y);
            if (at.x-side.x>cut.radius+1.f) CHECK(surfaceAt(mesh,side)>top-.35f);
        }
        plan->breaches=damage->breaches;
        const auto room=gen::interiorShell(*plan,int(plan->floors.size())-1);
        CHECK(surfaceAt(room.mesh,at)<top-1.f);
        const auto check=[&](const gen::CellColliders& data) {
            phys::World world;
            world.addStatic(data);
            const auto y=world.groundBelow(hit.x,hit.z,hit.y+60.,p.base-1.);
            CHECK(y<hit.y-1.);
            CHECK(y>=p.base+cut.bottom-.25f);
        };
        check(room.collision);
        check(gen::roof::colliders(cell,p,*damage,gen::buildingBoxes(p)));
    }
}

TEST_CASE("roof strike: a distant aircraft bomb reaches the next surface through the hole" * doctest::test_suite("full")) {
    const town::Plan plan(town::province::startingArea(town::planet(42)[0]));
    const grid::CellCoord cell{-15079,15754};
    weapons::AirBuildings trace(plan);
    Play play(plan,nullptr);
    for (const auto& building:gen::planCell(plan,cell)) {
        if (building.type!=gen::BuildingType::HighRise) continue;
        const auto room=gen::interiorPlan(building,grid::cellOrigin(cell));
        REQUIRE(room);
        const auto& top=room->floors.back();
        const auto mid=top.bounds.centre();
        const auto contact=room->world({mid.x,top.top,mid.y});
        const auto from=contact+glm::dvec3(0,40,0),to=contact-glm::dvec3(0,12,0);
        const auto first=trace.trace(from,to,{},play.fires());
        REQUIRE(first);
        REQUIRE(first->building.seed==building.seed);
        // Load the intact shell first, away from the detailed room.
        // On return the streamed cell must reproduce the same opening.
        Camera camera;
        const glm::dvec2 nearby(contact.x-175.,contact.z);
        const auto move=[&](glm::dvec2 at) {
            play.spawn(at,0);
            stream_test::until([&]{
                play.update({},{},1.f/60.f,camera);
                return play.settled();
            });
        };
        const auto support=[&] {
            return play.world().groundBelow(contact.x,contact.z,from.y,to.y);
        };
        move(nearby);
        REQUIRE(std::abs(support()-contact.y)<.2);
        play.bombBurst(first->point,{0,-1,0});
        const auto* damage=play.fires().state(cell,building.seed);
        REQUIRE(damage);
        REQUIRE(damage->breaches.size()==1);
        REQUIRE(damage->breaches.front().roof);
        const auto next=trace.trace(from,to,{},play.fires());
        REQUIRE(next);
        CHECK(next->building.seed==building.seed);
        CHECK(std::abs(next->point.y-building.base-top.base)<.02);
        CHECK(play.detonations().size()==1);
        CHECK(std::abs(support()-next->point.y)<.2);
        move(nearby+glm::dvec2(1800.,0.));
        move(nearby);
        CHECK(std::abs(support()-next->point.y)<.2);
        return;
    }
    FAIL("No reference tower");
}
TEST_CASE("roof strike: a setback above a damaged terrace keeps its upper floors") {
    const grid::CellCoord cell{1,1};
    auto p=target(gen::BuildingType::HighRise);
    p.centre={112,100};
    for (p.seed=42;p.seed<70;++p.seed) {
        p.footprint=gen::footprintOf(p.model());
        const auto plan=gen::interiorPlan(p,grid::cellOrigin(cell));
        REQUIRE(plan);
        for (auto k=plan->floors.size()-1;k>0;--k) {
            const auto& below=plan->floors[k-1];
            const auto& above=plan->floors[k];
            if (below.bounds.max.x<above.bounds.max.x+1.5f) continue;
            const auto mid=above.bounds.centre();
            const auto hit=plan->world({above.bounds.max.x+1.f,below.top,mid.y});
            fire::Scene fires;
            fires.impact(p,cell,{hit.x,hit.z},20.f,true,10.f,hit.y);
            const auto* damage=fires.state(cell,p.seed);
            REQUIRE(damage);
            REQUIRE(damage->breaches.size()==1);
            REQUIRE(damage->breaches.front().roof);
            CHECK(damage->breaches.front().top==below.top);
            const glm::vec2 probe(above.bounds.max.x-2.f,mid.y);
            std::vector<Vertex> mesh;
            MeshBuilder m(mesh);
            gen::generateBuilding(m,p.model(),0);
            const auto before=surfaceAt(mesh,probe);
            REQUIRE(before>below.top+1.f);
            gen::blastFacade(m,0,p,*damage,0);
            CHECK(std::abs(surfaceAt(mesh,probe)-before)<.01f);
            const auto point=plan->world({probe.x,0.f,probe.y});
            phys::World world;
            world.addStatic(gen::roof::colliders(cell,p,*damage,gen::buildingBoxes(p)));
            CHECK(world.groundBelow(point.x,point.z,p.base+before+20.f,p.base)>p.base+below.top+1.f);
            return;
        }
    }
    FAIL("No reference tower with a setback");
}
} // namespace
