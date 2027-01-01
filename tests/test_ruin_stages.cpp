#include "gen/ruins.hpp"
#include "fire.hpp"
#include "gen/occupants.hpp"
#include "play.hpp"
#include "stream_fixture.hpp"
#include "mesh_checks.hpp"
#include "physics.hpp"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
using fire::Stage;

gen::Placement house(gen::BuildingType type,std::uint64_t seed) {
    gen::Placement p;
    p.type=type;
    p.seed=seed;
    p.lot={{-14.f,-15.f},{14.f,15.f}};
    p.footprint=gen::footprintOf(p.model());
    p.centre={38.f,86.f};
    p.forward={.6f,.8f};
    p.base=14.85f;
    p.footing=13.7f;
    return p;
}

struct Remains {
    std::vector<gen::ColliderBox> boxes;
    std::vector<Vertex> near,middle,far;

    Remains(const gen::Placement& p,const fire::Structure& damage) {
        gen::CellColliders scene;
        gen::ruinBoxes(scene,p,damage);
        boxes=std::move(scene.boxes);
        for (auto& b:boxes) {
            REQUIRE(glm::all(glm::greaterThan(b.half,glm::vec3(0.f))));
            REQUIRE(glm::length(b.forward)==doctest::Approx(1.f));
            const glm::vec2 right(p.forward.y,-p.forward.x);
            const auto v=glm::vec2(b.centre.x,b.centre.z)-p.centre;
            b.centre={glm::dot(v,right),b.centre.y-p.base,glm::dot(v,p.forward)};
            b.forward={glm::dot(b.forward,right),glm::dot(b.forward,p.forward)};
        }
        int lod=0;
        for (auto* vertices:{&near,&middle,&far}) {
            MeshBuilder m(*vertices);
            gen::drawRuin(m,p,damage,lod++);
            mesh_checks::checkValid(*vertices,.995f);
            CHECK(std::none_of(vertices->begin(),vertices->end(),[](const auto& v) {
                return v.windowId || v.material==unsigned(Material::Glass) || v.material==unsigned(Material::Lamp);
            }));
        }
        CHECK(near.size()>middle.size());
        CHECK(middle.size()>far.size());
    }

    float heightAt(glm::vec2 q) const {
        float top=-1000.f;
        for (const auto& b:boxes) {
            const auto d=q-glm::vec2(b.centre.x,b.centre.z);
            const auto right=glm::vec2(b.forward.y,-b.forward.x);
            if (std::abs(glm::dot(d,right))<=b.half.x+.001f && std::abs(glm::dot(d,b.forward))<=b.half.z+.001f)
                top=std::max(top,b.centre.y+b.half.y);
        }
        return top;
    }

    bool blocks(glm::vec3 pos) const {
        for (const auto& b:boxes) {
            const auto d=pos-b.centre;
            const auto horizontal=glm::vec2(d.x,d.z);
            const auto right=glm::vec2(b.forward.y,-b.forward.x);
            if (std::abs(glm::dot(horizontal,right))<b.half.x &&
                std::abs(glm::dot(horizontal,b.forward))<b.half.z && std::abs(d.y)<b.half.y) return true;
        }
        return false;
    }
};
}

TEST_CASE("collapsed homes retain their doors and window voids while the roof falls in") {
    for (unsigned seed=0;seed<12;++seed) {
        CAPTURE(seed);
        const auto p=house(gen::BuildingType::Victorian,seed);
        const auto v=p.model().victorian;
        fire::Structure damage;
        damage.stage=Stage::Collapsed;
        damage.floors=v.facade.floors;
        const Remains first(p,damage);
        const auto& f=v.facade;
        const auto top=.5f+gen::facadeHeight(f);
        const float width=v.box.size().x;
        const auto bays=repeatAlong(width-2.f*f.corner,f.bay);
        const float left=v.box.min.x+f.corner;
        const float z=v.box.max.y-.15f;
        const float door=left+bays.centre(bays.count/2);
        CHECK_FALSE(first.blocks({door,1.3f,z}));
        CHECK(first.blocks({v.box.min.x+.05f,1.3f,z}));
        CHECK(first.heightAt({v.box.min.x+.05f,z})>top-.35f);
        CHECK_FALSE(first.blocks({left+bays.centre(0),1.94f,z}));
        CHECK(first.blocks({left+bays.centre(0),.44f,z}));
        const auto centre=v.box.centre();
        CHECK(first.heightAt(centre)<top-.5f);
        CHECK(std::any_of(first.far.begin(),first.far.end(),[&](const Vertex& x){
            return x.pos.y>top-.35f && std::abs(x.pos.z-v.box.max.y)<.05f;
        }));
        CHECK(std::any_of(first.near.begin(),first.near.end(),[](const Vertex& x) {
            return x.material==unsigned(Material::FloorBoards) && std::abs(x.normal.y)>.15f &&
                   std::abs(x.normal.y)<.95f;
        }));
    }
}

TEST_CASE("successive impacts remove the strike corner and leave a solid rubble heap") {
    for (auto type:{gen::BuildingType::Victorian,gen::BuildingType::Villa,gen::BuildingType::Barn,gen::BuildingType::Shed}) {
        for (unsigned seed=1;seed<7;++seed) {
            CAPTURE(type); CAPTURE(seed);
            const auto p=house(type,seed);
            const auto b=p.model();
            const auto wall=type==gen::BuildingType::Victorian ? b.victorian.box:
                            type==gen::BuildingType::Villa ? b.villa.box:p.footprint;
            fire::Structure damage;
            damage.hit={wall.max.x,1.f,wall.max.y};
            damage.stage=Stage::Shell;
            const Remains shell(p,damage);
            damage.stage=Stage::Rubble;
            const Remains rubble(p,damage);
            CHECK(shell.heightAt(wall.max-.08f)<1.55f);
            CHECK(shell.heightAt(wall.min+.08f)>1.29f);
            CHECK(rubble.heightAt(p.footprint.centre())>1.f);
            for (const auto& box:rubble.boxes) {
                if (std::min(box.half.x,box.half.z)<=.15f)
                    CHECK(box.centre.y+box.half.y<.51f);
            }
            const auto centre=p.footprint.centre();
            CHECK(std::any_of(rubble.far.begin(),rubble.far.end(),[&](const auto& x) {
                return glm::distance(centre,glm::vec2(x.pos.x,x.pos.z))<.03f && x.pos.y>1.5f;
            }));
            CHECK(rubble.near.size()>2000);
            CHECK(rubble.far.size()<rubble.near.size()/2);
        }
    }
}

TEST_CASE("ruin generation is stable when streamed again and accounts for fallen storeys") {
    const auto p=house(gen::BuildingType::Victorian,97);
    fire::Structure damage;
    damage.stage=Stage::Rubble;
    const Remains one(p,damage);
    damage.floors=2;
    const Remains two(p,damage);
    damage.floors=3;
    const Remains three(p,damage);
    const auto mid=p.footprint.centre();
    CHECK(two.heightAt(mid)>one.heightAt(mid)+.35f);
    CHECK(three.heightAt(mid)>two.heightAt(mid)+.35f);
    damage.floors=6;
    const Remains six(p,damage);
    CHECK(six.near.size()>one.near.size());
    CHECK(six.heightAt(p.footprint.centre())>one.heightAt(p.footprint.centre()));
    const Remains replay(p,damage);
    CHECK(std::equal(six.near.begin(),six.near.end(),replay.near.begin(),replay.near.end(),[](auto& a,auto& b) {
        return a.pos==b.pos && a.color==b.color && a.material==b.material;
    }));
}

TEST_CASE("Jolt rays pass through a burnt door, hit its pier and meet the raised rubble after demolition") {
    const auto p=house(gen::BuildingType::Victorian,53);
    const auto v=p.model().victorian;
    const auto& f=v.facade;
    const auto repeat=repeatAlong(v.box.size().x-2.f*f.corner,f.bay);
    const float door=v.box.min.x+f.corner+repeat.centre(repeat.count/2);
    const auto right=glm::vec2(p.forward.y,-p.forward.x);
    const auto toCell=[&](glm::vec2 local,float y) {
        const auto xz=p.centre+right*local.x+p.forward*local.y;
        return glm::vec3(xz.x,p.base+y,xz.y);
    };
    phys::World world;
    fire::Structure damage;
    damage.stage=Stage::Collapsed;
    gen::CellColliders first;
    first.cell={};
    gen::ruinBoxes(first,p,damage);
    const auto bodies=world.addStatic(first);
    world.step();
    JPH::BodyID hit;
    glm::vec3 point;
    const auto blocked=[&](float x) {
        return world.castRay(toCell({x,v.box.max.y+.31f},1.42f),{-p.forward.x,0,-p.forward.y},.72f,hit,point);
    };
    CHECK_FALSE(blocked(door));
    CHECK(blocked(v.box.min.x+.14f));
    world.remove(bodies);
    damage.stage=Stage::Rubble;
    gen::CellColliders last;
    last.cell={};
    gen::ruinBoxes(last,p,damage);
    const auto debris=world.addStatic(last);
    world.step();
    CHECK_FALSE(blocked(v.box.min.x+.14f));
    const auto up=toCell(p.footprint.centre()+glm::vec2(.11f,.16f),7.f);
    REQUIRE(world.castRay(up,{0,-1,0},10.f,hit,point));
    CHECK(point.y>p.base+1.f);
    world.remove(debris);
}

TEST_CASE("a fully scorched villa keeps brick walls without a furnished interior or roof") {
    for (unsigned seed=0;seed<100;++seed) {
        auto p=house(gen::BuildingType::Villa,seed);
        auto burn=fire::ignite(p,{},glm::dvec3(p.centre.x,p.base+1.,p.centre.y),0.);
        if (burn.catches) continue;
        burn.advance(179.);
        CHECK_FALSE(gen::useRemains(p,burn.view));
        burn.advance(181.);
        REQUIRE(burn.view.stage==Stage::Scorched);
        CHECK_FALSE(burn.view.ruined());
        REQUIRE(gen::useRemains(p,burn.view));
        const Remains shell(p,burn.view);
        CHECK(shell.heightAt(p.model().villa.box.centre())<.2f);
        for (auto mesh:{&shell.near,&shell.middle,&shell.far}) {
            CHECK(std::any_of(mesh->begin(),mesh->end(),[](const auto& v) {
                return v.material==unsigned(Material::Brick) && v.pos.y>1.5f;
            }));
        }
        p.type=gen::BuildingType::Office;
        CHECK_FALSE(gen::useRemains(p,burn.view));
        return;
    }
    FAIL("No non-collapsing villa seed");
}

TEST_CASE("fire closes an occupied villa and keeps it empty after streaming" * doctest::test_suite("full")) {
    const auto& plan=plan42();
    for (const auto& plot:plan.plots()) {
        const auto cell=grid::cellAt(plot.centre.x,plot.centre.y);
        for (const auto& b:gen::planCell(plan,cell)) {
            if (b.type!=gen::BuildingType::Villa) continue;
            const auto room=gen::interiorPlan(b,grid::cellOrigin(cell));
            if (!room || gen::occupants(*room,0).empty()) continue;
            const auto front=room->world(room->door+glm::vec3(0,0,1.25f));
            const auto hit=room->world(room->door+glm::vec3(0,1.f,0));
            if (fire::ignite(b,cell,hit,0.,false).catches) continue;
            const People people(42);
            Play play(plan,&people);
            Camera camera;
            auto advance=[&] { play.update({},{},1.f/60.f,camera); };
            auto move=[&](double dx) {
                play.spawn({front.x+dx,front.z},std::atan2(-room->front.x,room->front.y));
                stream_test::until([&] { advance(); return play.settled(); });
            };
            move(0.);
            REQUIRE(play.toggleInterior());
            REQUIRE(play.interior());
            REQUIRE(play.interior()->seed==b.seed);
            REQUIRE(play.residents().count()>0);
            play.fires().light(b,cell,hit);
            play.stageFire(181.,hit);
            advance();
            for (int visit=0;visit<2;++visit) {
                REQUIRE(play.fires().state(cell,b.seed));
                CHECK(play.fires().state(cell,b.seed)->stage==Stage::Scorched);
                CHECK_FALSE(play.interior());
                CHECK(play.residents().count()==0);
                CHECK_FALSE(play.toggleInterior());
                if (visit==0) { move(1800.); move(0.); }
            }
            return;
        }
    }
    FAIL("No occupied villa that survives the fire");
}
